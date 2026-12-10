#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
#include <semaphore.h>
#include "restaurant.h"
#include "restaurant_log.h"

#define TUID "tut69802"
#define QUEUE_CAPACITY 8

// Week 2 deliverables: 28/10
static void sleep_ms(int lo, int hi, unsigned int *seed)
{
    int ms = lo + rand_r(seed) % (hi - lo + 1); // localize seed and lock state
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static SimLog *g_log;
static Customer *g_customers;
static Waiter *g_waiters;
static WaitingQueue wq;
static OrderQueue oq;
static sem_t tables_sem;               /* counts free tables       */
static int *table_taken;               /* which tables are in use  */
static int num_tables;
static pthread_mutex_t table_lock = PTHREAD_MUTEX_INITIALIZER;
static atomic_int customers_served = 0;   /* customers who finished and left */
static _Atomic int sim_done = 0;          /* set once every customer has left */

static void wq_put(int id) // wait queue for customers
{
    pthread_mutex_lock(&wq.mutex);
    while (wq.count == wq.capacity)
        pthread_cond_wait(&wq.not_full, &wq.mutex);
    wq.buf[wq.tail] = id; // next empty 
    wq.tail = (wq.tail + 1) % wq.capacity;
    wq.count++;
    pthread_cond_signal(&wq.not_empty);
    pthread_mutex_unlock(&wq.mutex);
}

static int wq_get(void) // wait queue called by waiters to remove cid
{
    pthread_mutex_lock(&wq.mutex);
    while (wq.count == 0) {
        if (atomic_load(&sim_done)) {         
            pthread_mutex_unlock(&wq.mutex);
            return -1;
        }
        pthread_cond_wait(&wq.not_empty, &wq.mutex);
    }
    int id = wq.buf[wq.head];
    wq.head = (wq.head + 1) % wq.capacity;
    wq.count--;
    pthread_cond_signal(&wq.not_full);
    pthread_mutex_unlock(&wq.mutex);
    return id;
}

static int oq_put(Order o)  // order queue put for waiters
{
    pthread_mutex_lock(&oq.mutex);
    while (oq.count == oq.capacity)
        pthread_cond_wait(&oq.not_full, &oq.mutex);
    oq.buf[oq.tail] = o;
    oq.tail = (oq.tail + 1) % oq.capacity;
    int len = ++oq.count;
    pthread_cond_signal(&oq.not_empty);
    pthread_mutex_unlock(&oq.mutex);
    return len; // queue length after adding the order
}

static Order oq_get(void)  // order queue get for chefs
{
    pthread_mutex_lock(&oq.mutex);
    while (oq.count == 0) {
        if (atomic_load(&sim_done)) {          
            pthread_mutex_unlock(&oq.mutex);
            Order none = { -1, -1, NULL };
            return none;
        }
        pthread_cond_wait(&oq.not_empty, &oq.mutex);
    }
    Order o = oq.buf[oq.head];
    oq.head = (oq.head + 1) % oq.capacity;
    oq.count--;
    pthread_cond_signal(&oq.not_full);
    pthread_mutex_unlock(&oq.mutex);
    return o;
}

// People threads (cusotmer, waiter, chefs)

static void set_state(Customer *c, CustomerState s, const char *msg)
{
    pthread_mutex_lock(&c->meal_mutex); // lock the customer on meal mutex
    c->state = s; // update when safe
    int tid = c->table_id;
    pthread_mutex_unlock(&c->meal_mutex);
    log_customer_state(g_log, c->id, STATE_NAMES[s], tid, msg);
}

void release_customer_slot(Customer *c)
{
    pthread_mutex_lock(&table_lock);
    table_taken[c->table_id] = 0; // free
    pthread_mutex_unlock(&table_lock);
    sem_post(&tables_sem); 

    Waiter *w = &g_waiters[c->waiter_id];
    pthread_mutex_lock(&w->load_mutex);
    int load = --w->current_customer_count;
    log_waiter_load(g_log, w->id, c->id, load, "waiter released customer");
    pthread_cond_signal(&w->load_cond);
    pthread_mutex_unlock(&w->load_mutex);

    atomic_fetch_add(&customers_served, 1); // increment the number of customers served
}

void *customer_thread(void *arg)
{
    Customer *c = arg;
    unsigned int seed = c->id + 1;

    set_state(c, STATE_ARRIVING, "customer arrived");
    set_state(c, STATE_QUEUED, "customer queued for a table");
    wq_put(c->id); 

    // Handshake 1: wait for a waiter to seat us (it logs SEATED) 
    pthread_mutex_lock(&c->meal_mutex);
    while (c->state == STATE_QUEUED)
        pthread_cond_wait(&c->meal_cond, &c->meal_mutex);
    int table = c->table_id;
    pthread_mutex_unlock(&c->meal_mutex);

    sleep_ms(DECIDE_MIN_MS, DECIDE_MAX_MS, &seed);       // decide what to order

    pthread_mutex_lock(&c->meal_mutex);
    c->state = STATE_ORDERING;
    log_customer_state(g_log, c->id, STATE_NAMES[STATE_ORDERING], table, "customer ordering");
    pthread_cond_signal(&c->meal_cond); 
    pthread_mutex_unlock(&c->meal_mutex);

    set_state(c, STATE_WAITING_FOR_MEAL, "customer waiting for meal");

    //Handshake 2: wait for the chef to signal that the meal is ready
    pthread_mutex_lock(&c->meal_mutex);
    while (!c->meal_ready)
        pthread_cond_wait(&c->meal_cond, &c->meal_mutex);
    c->state = STATE_EATING;
    pthread_mutex_unlock(&c->meal_mutex);
    log_customer_state(g_log, c->id, STATE_NAMES[STATE_EATING], table, "customer eating");

    sleep_ms(EAT_MIN_MS, EAT_MAX_MS, &seed); // eating, no locks held
    set_state(c, STATE_LEAVING, "customer leaving");

    release_customer_slot(c); // call the new release function
    return NULL;
}


void *waiter_thread(void *arg)
{
    Waiter *w = arg;
    unsigned int seed = w->id + 1;

    for (;;) {
        // lock waiter until waiter has capacity to serve more customers or simulation is done
        pthread_mutex_lock(&w->load_mutex);
        while (w->current_customer_count >= MAX_CUSTOMERS_PER_WAITER && !atomic_load(&sim_done)) 
            pthread_cond_wait(&w->load_cond, &w->load_mutex);
        
        pthread_mutex_unlock(&w->load_mutex);

        int cid = wq_get(); 
        if (cid < 0)
            break;                     // break out of ;; if empty

        sem_wait(&tables_sem);         // waiter cannot proceed until a table is free
        int table = -1;

        pthread_mutex_lock(&table_lock);
        for (int i = 0; table < 0 && i < num_tables; i++) {
            if (!table_taken[i]) {
                table_taken[i] = 1;
                table = i;
            }
        }
        pthread_mutex_unlock(&table_lock);

        // seating the customer = load++
        pthread_mutex_lock(&w->load_mutex); 
        int load = ++w->current_customer_count;
        log_waiter_load(g_log, w->id, cid, load, "waiter seated customer");
        pthread_mutex_unlock(&w->load_mutex);

        /* customer wakes, waiter logs the table and both c and w ids */
        Customer *c = &g_customers[cid];
        pthread_mutex_lock(&c->meal_mutex);
        c->table_id = table;
        c->waiter_id = w->id;
        c->state = STATE_SEATED; 
        log_customer_state(g_log, c->id, STATE_NAMES[STATE_SEATED], table, "customer seated"); // new log
        pthread_cond_signal(&c->meal_cond); // customer wakes up
        pthread_mutex_unlock(&c->meal_mutex);

        // wait for customer to order but customer may already ORDERED by the time we get the lock back, so test for "still SEATED" not "!ORDERING"
        pthread_mutex_lock(&c->meal_mutex);
        while (c->state == STATE_SEATED)
            pthread_cond_wait(&c->meal_cond, &c->meal_mutex);
        pthread_mutex_unlock(&c->meal_mutex);

        Order o = { cid, w->id, MENU[rand_r(&seed)% MENU_SIZE] };  // order struct
        int len = oq_put(o);
        log_order_queued(g_log, w->id, cid, o.item, len);
    }
    return NULL;
}

void *chef_thread(void *arg)
{
    int id = *(int *)arg;
    unsigned int seed = id + 1;

    for (;;) {
        Order o = oq_get();
        if (o.customer_id < 0)
            break;       
        sleep_ms(COOK_MIN_MS, COOK_MAX_MS, &seed);

        Customer *c = &g_customers[o.customer_id];
        pthread_mutex_lock(&c->meal_mutex);
        log_meal_ready(g_log, id, o.customer_id, o.item);
        c->meal_ready = 1; // meal is ready
        pthread_cond_signal(&c->meal_cond); // signal the customer that the meal is ready
        pthread_mutex_unlock(&c->meal_mutex);
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    int customers_count = TOTAL_CUSTOMERS;
    int tables_count = 5;
    int waiters_count = NUM_WAITERS;
    int chefs_count = NUM_CHEFS;

    if (argc != 1 && argc != 5) {
        fprintf(stderr, "Usage: %s [customers tables waiters chefs]\n", argv[0]);
        return 1;
    }
    if (argc == 5) {
        customers_count = atoi(argv[1]);
        tables_count = atoi(argv[2]);
        waiters_count = atoi(argv[3]);
        chefs_count = atoi(argv[4]);
    }
    if (customers_count < 1 || customers_count > TOTAL_CUSTOMERS ||
        tables_count < 1 || waiters_count < 1 || waiters_count > NUM_WAITERS ||
        chefs_count < 1 || chefs_count > NUM_CHEFS) {
        fprintf(stderr, "Invalid arguments. Check the allowed limits.\n");
        return 1;
    }

    Customer *customers = malloc(customers_count * sizeof(Customer));
    Waiter *waiters = malloc(waiters_count * sizeof(Waiter));
    pthread_t *customer_threads = malloc(customers_count * sizeof(pthread_t));
    pthread_t *waiter_threads = malloc(waiters_count * sizeof(pthread_t));
    pthread_t *chef_threads = malloc(chefs_count * sizeof(pthread_t));
    int *chef_ids = malloc(chefs_count * sizeof(int));
    table_taken = calloc(tables_count, sizeof(int));
    wq.buf = malloc(QUEUE_CAPACITY * sizeof(int));
    oq.buf = malloc(QUEUE_CAPACITY * sizeof(Order));
    SimLog *log = log_init("simulation.log", TUID, customers_count,
                           tables_count, waiters_count, chefs_count);

    if (!customers || !waiters || !customer_threads || !waiter_threads ||
        !chef_threads || !chef_ids || !table_taken || !wq.buf || !oq.buf || !log) {
        fprintf(stderr, "Could not allocate memory or open simulation.log.\n");
        return 1;
    }

    g_log = log;
    g_customers = customers;
    g_waiters = waiters;
    num_tables = tables_count;
    sem_init(&tables_sem, 0, tables_count);
    wq.capacity = oq.capacity = QUEUE_CAPACITY;
    pthread_mutex_init(&wq.mutex, NULL);
    pthread_mutex_init(&oq.mutex, NULL);
    pthread_cond_init(&wq.not_empty, NULL);
    pthread_cond_init(&wq.not_full, NULL);
    pthread_cond_init(&oq.not_empty, NULL);
    pthread_cond_init(&oq.not_full, NULL);

    // initialize customers, waiters, and chefs
    for (int i = 0; i < customers_count; i++) {
        customers[i] = (Customer){ .id = i, .state = STATE_ARRIVING,
                                   .table_id = -1, .waiter_id = -1, .meal_ready = 0 };
        pthread_mutex_init(&customers[i].meal_mutex, NULL);
        pthread_cond_init(&customers[i].meal_cond, NULL);
    }
    for (int i = 0; i < waiters_count; i++) {
        waiters[i] = (Waiter){ .id = i };
        pthread_mutex_init(&waiters[i].load_mutex, NULL);
        pthread_cond_init(&waiters[i].load_cond, NULL);
        pthread_create(&waiter_threads[i], NULL, waiter_thread, &waiters[i]);
    }
    for (int i = 0; i < chefs_count; i++) {
        chef_ids[i] = i;
        pthread_create(&chef_threads[i], NULL, chef_thread, &chef_ids[i]);
    }

    // open the doors for customers
    for (int i = 0; i < customers_count; i++)
        pthread_create(&customer_threads[i], NULL, customer_thread, &customers[i]);

    // join everyone's threads
    for (int i = 0; i < customers_count; i++)
        pthread_join(customer_threads[i], NULL);

    atomic_store(&sim_done, 1); // shutdown sim

    pthread_mutex_lock(&wq.mutex);
    pthread_cond_broadcast(&wq.not_empty);
    pthread_cond_broadcast(&wq.not_full);
    pthread_mutex_unlock(&wq.mutex);

    pthread_mutex_lock(&oq.mutex);
    pthread_cond_broadcast(&oq.not_empty);
    pthread_cond_broadcast(&oq.not_full);
    pthread_mutex_unlock(&oq.mutex);

    for (int i = 0; i < waiters_count; i++) {      // waiters blocked on load_cond
        pthread_mutex_lock(&waiters[i].load_mutex);
        pthread_cond_broadcast(&waiters[i].load_cond);
        pthread_mutex_unlock(&waiters[i].load_mutex);
    }

    for (int i = 0; i < waiters_count; i++)
        pthread_join(waiter_threads[i], NULL);
    for (int i = 0; i < chefs_count; i++)
        pthread_join(chef_threads[i], NULL);

    log_sim_end(log, atomic_load(&customers_served));
    log_destroy(log);

    // destroy locks after joins
    for (int i = 0; i < customers_count; i++) {
        pthread_mutex_destroy(&customers[i].meal_mutex);
        pthread_cond_destroy(&customers[i].meal_cond);
    }
    for (int i = 0; i < waiters_count; i++) {
        pthread_mutex_destroy(&waiters[i].load_mutex);
        pthread_cond_destroy(&waiters[i].load_cond);
    }
    pthread_mutex_destroy(&wq.mutex);
    pthread_cond_destroy(&wq.not_empty);
    pthread_cond_destroy(&wq.not_full);
    pthread_mutex_destroy(&oq.mutex);
    pthread_cond_destroy(&oq.not_empty);
    pthread_cond_destroy(&oq.not_full);
    sem_destroy(&tables_sem);

    free(customers); free(waiters); free(customer_threads);
    free(waiter_threads); free(chef_threads); free(chef_ids);
    free(table_taken); free(wq.buf); free(oq.buf);
    return 0;
}
CC     = gcc
CFLAGS = -Wall -Wextra -g -fsanitize=thread
LDLIBS  = -lpthread
all: restaurant

restaurant: restaurant.c restaurant.h restaurant_log.c restaurant_log.h
	$(CC) $(CFLAGS) -o restaurant restaurant.c restaurant_log.c $(LDLIBS)

# Keep the old target name working
compile: restaurant

baseline: restaurant
	./restaurant 20 5 3 2

minimal: restaurant
	./restaurant 5 2 1 1

table: restaurant
	./restaurant 15 3 3 2

waiter: restaurant
	./restaurant 20 8 2 2

# Run all four configurations
test: baseline minimal table waiter

clean:
	rm -f restaurant simulation.log log_*.log

.PHONY: all compile baseline minimal table waiter test clean
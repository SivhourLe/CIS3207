CC      = gcc
CFLAGS  = -Wall -Wextra -std=gnu11 -g
LIB     = libfs.a
PROGS   = test_week1 test_week2 test_week3 persist_write persist_check \
          demo_run1 demo_run2

all: $(LIB) $(PROGS)

disk.o: disk.c disk.h
	$(CC) -Wall -g -c disk.c -o disk.o

fs.o: fs.c fs.h disk.h
	$(CC) $(CFLAGS) -c fs.c -o fs.o

$(LIB): fs.o disk.o
	ar rcs $@ fs.o disk.o

test_week1: test_week1.c $(LIB)
	$(CC) $(CFLAGS) $< -L. -lfs -o $@

test_week2: test_week2.c $(LIB)
	$(CC) $(CFLAGS) $< -L. -lfs -o $@

test_week3: test_week3.c $(LIB)
	$(CC) $(CFLAGS) $< -L. -lfs -o $@

persist_write: persist_write.c $(LIB)
	$(CC) $(CFLAGS) $< -L. -lfs -o $@

persist_check: persist_check.c $(LIB)
	$(CC) $(CFLAGS) $< -L. -lfs -o $@

demo_run1: demo_run1.c $(LIB)
	$(CC) $(CFLAGS) $< -L. -lfs -o $@

demo_run2: demo_run2.c $(LIB)
	$(CC) $(CFLAGS) $< -L. -lfs -o $@

# the demo application: two separate processes on the same disk
demo: all
	rm -f demo.disk
	./demo_run1 demo.disk
	./demo_run2 demo.disk
	rm -f demo.disk

# all in-process tests, the two-program persistence test, then the demo
test: all
	./test_week1
	./test_week2
	./test_week3
	rm -f persist.disk
	./persist_write persist.disk
	./persist_check persist.disk
	rm -f persist.disk
	rm -f demo.disk
	./demo_run1 demo.disk
	./demo_run2 demo.disk
	rm -f demo.disk

clean:
	rm -f *.o $(LIB) $(PROGS) *.disk

.PHONY: all test demo clean

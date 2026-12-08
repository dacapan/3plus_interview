CC     ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2
OBJS    = harness.o protocol.o

harness: $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $@

%.o: %.c protocol.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f harness *.o
.PHONY: clean

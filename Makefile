CC      ?= gcc
CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -g -Iinclude

# Üye 2'nin modülü hazır olana kadar stub ile derlenir.
# Gerçek modül gelince: make ROUTING_SRC="src/protocol.c src/topic.c src/queue.c"
ROUTING_SRC ?= tests/stubs/routing_stub.c

SRC := src/main.c src/broker.c $(ROUTING_SRC)
OBJ := $(SRC:.c=.o)

broker: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f broker $(OBJ)

.PHONY: clean

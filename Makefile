CC ?= gcc
CFLAGS ?= -std=c99 -Wall -Wextra -I src

.PHONY: all test clean

all: build/test_can_bus build/obc

build:
	mkdir -p build

build/test_can_bus: src/can_bus.c src/can_bus.h tests/test_can_bus.c | build
	$(CC) $(CFLAGS) src/can_bus.c tests/test_can_bus.c -o $@

build/obc: src/can_bus.c src/can_bus.h src/protocol.h src/obc.c | build
	$(CC) $(CFLAGS) src/can_bus.c src/obc.c -o $@

test: build/test_can_bus
	./build/test_can_bus

clean:
	rm -rf build/

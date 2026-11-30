CC ?= gcc
CFLAGS ?= -std=c99 -Wall -Wextra -I src

.PHONY: all test clean

all: build/test_can_bus build/test_failover_logic build/obc

build:
	mkdir -p build

build/test_can_bus: src/can_bus.c src/can_bus.h tests/test_can_bus.c | build
	$(CC) $(CFLAGS) src/can_bus.c tests/test_can_bus.c -o $@

build/test_failover_logic: tests/test_failover_logic.c src/failover_logic.h | build
	$(CC) $(CFLAGS) tests/test_failover_logic.c -o $@

build/obc: src/can_bus.c src/can_bus.h src/protocol.h src/obc.c | build
	$(CC) $(CFLAGS) src/can_bus.c src/obc.c -o $@

test: build/test_can_bus build/test_failover_logic build/obc
	./build/test_failover_logic
	./build/test_can_bus
	./tests/test_failover.sh

clean:
	rm -rf build/

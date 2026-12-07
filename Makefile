CC ?= gcc
CFLAGS ?= -std=c99 -Wall -Wextra -I src

.PHONY: all unit test clean

all: build/test_can_bus build/test_failover_logic build/test_codec \
	build/obc build/eps_sim

build:
	mkdir -p build

build/test_can_bus: src/can_bus.c src/can_bus.h tests/test_can_bus.c | build
	$(CC) $(CFLAGS) src/can_bus.c tests/test_can_bus.c -o $@

build/test_failover_logic: tests/test_failover_logic.c src/failover_logic.h | build
	$(CC) $(CFLAGS) tests/test_failover_logic.c -o $@

build/test_codec: src/codec.c src/codec.h src/protocol.h tests/test_codec.c | build
	$(CC) $(CFLAGS) src/codec.c tests/test_codec.c -o $@

build/obc: src/can_bus.c src/can_bus.h src/codec.c src/codec.h \
	src/protocol.h src/obc.c | build
	$(CC) $(CFLAGS) src/can_bus.c src/codec.c src/obc.c -o $@

build/eps_sim: src/can_bus.c src/can_bus.h src/codec.c src/codec.h \
	src/protocol.h src/eps_sim.c | build
	$(CC) $(CFLAGS) src/can_bus.c src/codec.c src/eps_sim.c -o $@

unit: build/test_failover_logic build/test_codec
	./build/test_failover_logic
	./build/test_codec

test: build/test_can_bus build/test_failover_logic build/test_codec \
	build/obc build/eps_sim
	./build/test_failover_logic
	./build/test_codec
	./build/test_can_bus
	./tests/test_failover.sh

clean:
	rm -rf build/

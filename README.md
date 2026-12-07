# Redundant OBC CAN

**A C-based satellite OBC failover demonstrator using SocketCAN, a simulated EPS, and a live Python bus monitor.**

[![CI](https://github.com/sarah18-z/redundant-obc-can/actions/workflows/ci.yml/badge.svg)](https://github.com/sarah18-z/redundant-obc-can/actions/workflows/ci.yml)

## Overview

Spacecraft depend on onboard computers (OBCs) to operate payloads and monitor
subsystems. A single OBC failure can interrupt those functions, so this project
demonstrates a redundant pair with deterministic failover over a CAN bus.

Two C OBC processes exchange heartbeats. One becomes active and can command a
simulated Electrical Power System (EPS); the other monitors its peer and takes
over if the active OBC becomes silent. A Python curses monitor provides a
read-only view of bus traffic, telemetry, OBC roles, and failover events.
Everything runs locally on Linux using the virtual CAN interface `vcan0`.

### Architecture

```mermaid
flowchart LR
    A["OBC-A<br/>C controller"] <-->|"heartbeats<br/>commands / telemetry requests"| BUS(("vcan0<br/>SocketCAN"))
    B["OBC-B<br/>C controller"] <-->|"heartbeats<br/>commands / telemetry requests"| BUS
    EPS["EPS simulator<br/>C"] <-->|"requests / telemetry<br/>commands"| BUS
    MON["Bus monitor<br/>Python curses<br/>(listen-only)"] -. "receives frames" .-> BUS
```

### CAN protocol

Identifiers, periods, and payloads are defined in [`src/protocol.h`](src/protocol.h).
CAN data uses a maximum of 8 bytes; multi-byte telemetry fields are little-endian.

| ID | Name | Sender | Period | Payload |
| --- | --- | --- | --- | --- |
| `0x100` | OBC-A heartbeat | OBC-A | 100 ms | Role byte (`0` standby, `1` active), 8-bit counter |
| `0x101` | OBC-B heartbeat | OBC-B | 100 ms | Role byte (`0` standby, `1` active), 8-bit counter |
| `0x200` | Telemetry request | Active OBC | 1000 ms | Request; no payload fields |
| `0x201` | EPS telemetry | EPS simulator | On request | Voltage (mV, `uint16`), current (mA, `uint16`), temperature (centi-degrees C, `int16`) |
| `0x300` | EPS load command | Active OBC | On user command | `0x01` load off, `0x02` load on |

### Failover state machine

```mermaid
stateDiagram-v2
    [*] --> STARTUP
    STARTUP --> STANDBY: peer reports ACTIVE
    STARTUP --> ACTIVE: startup timeout; OBC-A wins / no active peer
    STARTUP --> STANDBY: startup timeout; OBC-B and no active peer
    STANDBY --> ACTIVE: peer silent for more than 500 ms
    STANDBY --> STANDBY: peer heartbeat received
    ACTIVE --> ACTIVE: peer silent or OBC-A retains split-brain priority
    ACTIVE --> STANDBY: OBC-B sees OBC-A ACTIVE
```

The startup decision waits for the 500 ms heartbeat timeout if no active peer
is observed. If both report active after a simultaneous startup, OBC-A retains
priority and OBC-B yields; an OBC that sees an active peer during startup
enters `STANDBY`.

## Quick start

### Prerequisites

- Ubuntu or another Linux system with SocketCAN support
- `gcc`, `make`, and `ip` (`build-essential` and `iproute2` on Ubuntu)
- Permission to run `sudo modprobe` and configure a network interface
- Python 3 for the optional curses bus monitor; it uses only the standard library

### Build and test

```sh
./tools/setup_vcan.sh
make
make unit
make test
```

`make unit` runs the failover-logic and telemetry-codec unit tests without
requiring a CAN interface. `make test` also runs SocketCAN and OBC failover
integration tests, so it requires `vcan0`.

### Five-terminal demo

After building and bringing up `vcan0`, open five terminals in the project root:

1. `./tools/setup_vcan.sh` (run once; it may request sudo)
2. `./build/eps_sim`
3. `./build/obc A`
4. `./build/obc B`
5. `python3 tools/bus_monitor.py`

At startup, OBC-A is the active controller. Type `on` in its terminal and
observe the command and updated EPS telemetry in the monitor. Stop OBC-A with
Ctrl+C; after the heartbeat timeout, OBC-B takes over. Press `q` to exit the
monitor. To record received frames as CSV, start it with
`python3 tools/bus_monitor.py --log bus.csv`.

### Bus monitor

![Python curses bus monitor showing OBC status, EPS telemetry, and CAN frame counters](docs/monitor.png)

## Design decisions

- **500 ms heartbeat timeout:** heartbeats arrive every 100 ms, allowing several
  missed messages before declaring an OBC silent.
- **Failover without pre-emption:** a standby OBC takes over only after its peer
  is silent; it does not seize control while receiving the peer's heartbeat.
- **Deterministic split-brain handling:** if both OBCs report `ACTIVE` after a
  simultaneous startup, OBC-A retains priority and OBC-B yields. During
  startup, an OBC that observes an active peer enters `STANDBY`.
- **Pure, testable failover logic:** state transitions are isolated in
  [`src/failover_logic.h`](src/failover_logic.h), separate from socket and
  terminal I/O.
- **Explicit little-endian codec:** EPS telemetry uses fixed-width integers and
  a shared codec in [`src/codec.c`](src/codec.c), avoiding dependence on
  platform struct layout.
- **Read-only monitor:** the Python tool listens to SocketCAN and never sends
  CAN frames.

## Testing

- **Unit tests:** `tests/test_failover_logic.c` checks state transitions;
  `tests/test_codec.c` checks little-endian telemetry encoding and decoding.
  Run both with `make unit`.
- **SocketCAN test:** `tests/test_can_bus.c` checks CAN frame transmission and
  reception on `vcan0`.
- **Failover integration test:** `tests/test_failover.sh` starts both OBCs,
  stops OBC-A, and checks that OBC-B reports a takeover.
- **CI:** GitHub Actions always builds and runs unit tests. It attempts to
  enable `vcan`; if successful, it also runs `make test`.

## Project structure

```text
src/       OBC, EPS simulator, CAN bus, telemetry codec, and protocol
tests/     Unit tests and SocketCAN/failover integration tests
tools/     vcan setup script and Python bus monitor
docs/      Project journal and monitor screenshot
.github/   GitHub Actions CI workflow
Makefile   Build and test targets
```

## Next steps

- Explore CAN FD for higher data rates and larger payloads.
- Map the application protocol to CCSDS/PUS concepts.
- Port the OBC software to FreeRTOS on STM32.
- Validate the design with hardware-in-the-loop tests.

## Author

[Sarah Zemirli on LinkedIn](https://www.linkedin.com/in/sarah-zemirli-1011a2190/)

#!/usr/bin/env python3
"""Read-only curses monitor for the project's SocketCAN protocol."""

import curses
import socket
import struct
import sys
import time


FRAME = struct.Struct("<IB3x8s")
HEARTBEAT_TIMEOUT_MS = 500
REFRESH_SECONDS = 0.2
INTERFACE = "vcan0"

HEARTBEATS = {
    0x100: "OBC-A",
    0x101: "OBC-B",
}
ROLE_NAMES = {
    0: "STANDBY",
    1: "ACTIVE",
}


def timestamp():
    return time.strftime("%H:%M:%S", time.localtime())


def add_line(screen, row, column, text, attribute=0):
    height, width = screen.getmaxyx()
    if row < height and column < width - 1:
        screen.addnstr(row, column, text, width - column - 1, attribute)


def log_event(events, message):
    events.insert(0, "{} {}".format(timestamp(), message))
    del events[10:]


def update_active_obc(state, obc_name, role):
    previous = state["active_obc"]
    if role == "ACTIVE":
        current = obc_name
    elif previous == obc_name:
        other_name = "OBC-B" if obc_name == "OBC-A" else "OBC-A"
        other = state["obcs"][other_name]
        current = other_name if not other["silent"] and \
            other["role"] == "ACTIVE" else None
    else:
        return

    if current != previous:
        state["active_obc"] = current
        if previous is not None and current is not None:
            log_event(state["events"],
                      "Basculement detecte : {} -> {}".format(previous, current))
        elif current is not None:
            log_event(state["events"], "{} devient ACTIVE".format(current))
        else:
            log_event(state["events"], "{} n'est plus ACTIVE".format(previous))


def process_frame(state, can_id, dlc, data, log_file):
    frame_id = can_id & socket.CAN_EFF_MASK
    state["counts"][frame_id] = state["counts"].get(frame_id, 0) + 1
    frame_data = data[:min(dlc, 8)]

    if log_file is not None:
        log_file.write("{:.3f},0x{:03X},{}\n".format(
            time.time(), frame_id, frame_data.hex()))
        log_file.flush()

    if frame_id in HEARTBEATS and dlc >= 2:
        obc_name = HEARTBEATS[frame_id]
        obc = state["obcs"][obc_name]
        if obc["last_seen"] is not None and not obc["silent"] and \
                (time.monotonic() - obc["last_seen"]) * 1000.0 > \
                HEARTBEAT_TIMEOUT_MS:
            obc["silent"] = True
            log_event(state["events"], "{} silencieux".format(obc_name))
        if obc["silent"]:
            log_event(state["events"], "{} de retour".format(obc_name))
        obc["silent"] = False
        obc["last_seen"] = time.monotonic()
        obc["counter"] = data[1]
        obc["role"] = ROLE_NAMES.get(data[0], "STARTUP")
        update_active_obc(state, obc_name, obc["role"])
    elif frame_id == 0x201 and dlc >= 6:
        voltage_mv, current_ma, temp_cdeg = struct.unpack("<HHh", data[:6])
        state["telemetry"] = (
            voltage_mv / 1000.0,
            current_ma / 1000.0,
            temp_cdeg / 100.0,
            time.monotonic(),
        )
    elif frame_id == 0x300 and dlc >= 1:
        command = data[0]
        if command == 0x02:
            state["load"] = "ON"
            command_name = "LOAD_ON"
        elif command == 0x01:
            state["load"] = "OFF"
            command_name = "LOAD_OFF"
        else:
            state["load"] = "INCONNUE (0x{:02X})".format(command)
            command_name = "commande inconnue 0x{:02X}".format(command)
        log_event(state["events"], "Commande {}".format(command_name))


def draw_dashboard(screen, state, now, red, green):
    screen.erase()
    add_line(screen, 0, 0, "Moniteur CAN - vcan0 (ecoute seule)   q: quitter",
             curses.A_BOLD)
    add_line(screen, 2, 0, "ORDINATEURS DE BORD", curses.A_BOLD)

    for row, name in enumerate(("OBC-A", "OBC-B"), start=3):
        obc = state["obcs"][name]
        age_ms = None if obc["last_seen"] is None else \
            (now - obc["last_seen"]) * 1000.0
        silent = age_ms is not None and age_ms > HEARTBEAT_TIMEOUT_MS
        age_text = "--" if age_ms is None else "{:.0f} ms".format(age_ms)
        role_text = "dernier connu : {}".format(obc["role"]) if silent else \
            "role: {}".format(obc["role"])
        role_attribute = curses.A_DIM if silent else 0
        add_line(screen, row, 0, "{}  ".format(name))
        add_line(screen, row, len(name) + 2, role_text, role_attribute)
        details_column = len(name) + 4 + len(role_text)
        add_line(
            screen, row, details_column,
            "  compteur: {:3s}  age: {:>7s}".format(
                "--" if obc["counter"] is None else str(obc["counter"]),
                age_text))
        if silent:
            add_line(screen, row, 62, "SILENCIEUX", red)

    add_line(screen, 6, 0, "TELEMETRIE EPS", curses.A_BOLD)
    telemetry = state["telemetry"]
    if telemetry is None:
        add_line(screen, 7, 0, "Tension: -- V   Courant: -- A   Temperature: -- C   age: --")
    else:
        voltage, current, temperature, received_at = telemetry
        age_ms = (now - received_at) * 1000.0
        add_line(screen, 7, 0,
                 "Tension: {:.3f} V   Courant: {:.3f} A   Temperature: {:.2f} C   age: {:.0f} ms"
                 .format(voltage, current, temperature, age_ms))

    add_line(screen, 9, 0, "CHARGE: {}".format(state["load"]), curses.A_BOLD)
    active = state["active_obc"] or "aucun connu"
    add_line(screen, 10, 0, "OBC actif observe: {}".format(active), green)

    add_line(screen, 12, 0, "10 DERNIERS EVENEMENTS", curses.A_BOLD)
    _, width = screen.getmaxyx()
    counts_column = max(0, width - 25)
    add_line(screen, 12, counts_column, "COMPTEURS ID", curses.A_BOLD)
    for row, event in enumerate(state["events"], start=13):
        add_line(screen, row, 0, event[:max(0, counts_column - 2)])

    height, _ = screen.getmaxyx()
    for index, can_id in enumerate(sorted(state["counts"]), start=13):
        if index >= height:
            break
        add_line(screen, index, counts_column,
                 "0x{:03X}: {}".format(can_id, state["counts"][can_id]))
    screen.refresh()


def run_monitor(screen, sock, log_file):
    state = {
        "obcs": {
            "OBC-A": {"role": "STARTUP", "counter": None,
                      "last_seen": None, "silent": False},
            "OBC-B": {"role": "STARTUP", "counter": None,
                      "last_seen": None, "silent": False},
        },
        "telemetry": None,
        "load": "INCONNUE",
        "active_obc": None,
        "events": [],
        "counts": {},
    }
    red = green = 0
    if curses.has_colors():
        curses.start_color()
        curses.init_pair(1, curses.COLOR_RED, curses.COLOR_BLACK)
        curses.init_pair(2, curses.COLOR_GREEN, curses.COLOR_BLACK)
        red = curses.color_pair(1) | curses.A_BOLD
        green = curses.color_pair(2)

    screen.nodelay(True)
    next_refresh = 0.0
    while True:
        if screen.getch() in (ord("q"), ord("Q")):
            return

        while True:
            try:
                frame = sock.recv(FRAME.size)
            except BlockingIOError:
                break
            can_id, dlc, data = FRAME.unpack(frame)
            process_frame(state, can_id, dlc, data, log_file)

        now = time.monotonic()
        for name, obc in state["obcs"].items():
            if obc["last_seen"] is not None and \
                    not obc["silent"] and \
                    (now - obc["last_seen"]) * 1000.0 > HEARTBEAT_TIMEOUT_MS:
                obc["silent"] = True
                log_event(state["events"], "{} silencieux".format(name))

        if now >= next_refresh:
            draw_dashboard(screen, state, now, red, green)
            next_refresh = now + REFRESH_SECONDS
        time.sleep(0.02)


def parse_arguments(arguments):
    if not arguments:
        return None
    if len(arguments) == 2 and arguments[0] == "--log":
        return arguments[1]
    raise ValueError("usage: bus_monitor.py [--log fichier.csv]")


def main():
    try:
        log_path = parse_arguments(sys.argv[1:])
    except ValueError as error:
        print(error, file=sys.stderr)
        return 2

    sock = None
    log_file = None
    try:
        sock = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
        sock.bind((INTERFACE,))
        sock.setblocking(False)

        if log_path is not None:
            log_file = open(log_path, "a", encoding="utf-8")
            if log_file.tell() == 0:
                log_file.write("temps,id,donnees_hex\n")

        curses.wrapper(run_monitor, sock, log_file)
    except OSError as error:
        print("Erreur moniteur CAN: {}".format(error), file=sys.stderr)
        return 1
    finally:
        if log_file is not None:
            log_file.close()
        if sock is not None:
            sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())

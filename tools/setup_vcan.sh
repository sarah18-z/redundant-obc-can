#!/bin/bash
set -eu

if ! command -v ip >/dev/null 2>&1; then
    echo "Erreur : la commande ip est introuvable." >&2
    exit 1
fi

sudo modprobe vcan

if ip link show dev vcan0 >/dev/null 2>&1; then
    sudo ip link set dev vcan0 up
else
    sudo ip link add dev vcan0 type vcan
    sudo ip link set dev vcan0 up
fi

echo "Interface vcan0 prete."

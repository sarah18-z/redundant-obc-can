#!/bin/bash
set -u

log_a=$(mktemp "${TMPDIR:-/tmp}/test_failover_A.XXXXXX") || {
    echo "TEST ECHEC : impossible de creer le journal temporaire d'OBC-A." >&2
    exit 1
}
log_b=$(mktemp "${TMPDIR:-/tmp}/test_failover_B.XXXXXX") || {
    rm -f -- "$log_a"
    echo "TEST ECHEC : impossible de creer le journal temporaire d'OBC-B." >&2
    exit 1
}

a_pid=
b_pid=
result=0

cleanup()
{
    if [[ -n "$a_pid" ]] && kill -0 "$a_pid" 2>/dev/null; then
        kill -INT "$a_pid" 2>/dev/null || true
        wait "$a_pid" 2>/dev/null || true
    fi
    if [[ -n "$b_pid" ]] && kill -0 "$b_pid" 2>/dev/null; then
        kill -INT "$b_pid" 2>/dev/null || true
        wait "$b_pid" 2>/dev/null || true
    fi
    rm -f -- "$log_a" "$log_b"
}
trap cleanup EXIT

./build/obc A >"$log_a" 2>&1 &
a_pid=$!
./build/obc B >"$log_b" 2>&1 &
b_pid=$!

if ! sleep 1; then
    result=1
fi

if kill -0 "$a_pid" 2>/dev/null; then
    if ! kill -INT "$a_pid"; then
        result=1
    fi
else
    result=1
fi

wait "$a_pid"
a_status=$?
a_pid=
if [[ $a_status -ne 0 ]]; then
    result=1
fi

if ! sleep 1; then
    result=1
fi
if ! grep -q "BASCULEMENT" "$log_b"; then
    result=1
fi

if kill -0 "$b_pid" 2>/dev/null; then
    if ! kill -INT "$b_pid"; then
        result=1
    fi
else
    result=1
fi

wait "$b_pid"
b_status=$?
b_pid=
if [[ $b_status -ne 0 ]]; then
    result=1
fi

if [[ $result -eq 0 ]]; then
    echo "TEST OK"
else
    echo "TEST ECHEC"
    cat "$log_a" "$log_b" >&2
fi

exit "$result"

#!/bin/sh
set -eu

image=${1:-obsinos-nettest.iso}
timeout_seconds=${QEMU_NETTEST_TIMEOUT:-110}
log=$(mktemp)
qemu_debug=$(mktemp)
debugcon_log=$(mktemp)
trap 'rm -f "$log" "$qemu_debug" "$debugcon_log"' EXIT HUP INT TERM

if ! command -v qemu-system-x86_64 >/dev/null 2>&1; then
    echo "qemu-system-x86_64 is required (install qemu-system-x86)." >&2
    exit 2
fi
if ! command -v timeout >/dev/null 2>&1; then
    echo "timeout is required (coreutils)." >&2
    exit 2
fi

set +e
timeout "${timeout_seconds}s" qemu-system-x86_64 \
    -machine q35 -cpu max -m 512M -cdrom "$image" -boot d \
    -nic user,model=e1000 -display none -serial stdio -monitor none \
    -no-user-config -boot menu=off \
    -no-reboot -no-shutdown \
    -device isa-debug-exit,iobase=0xf4,iosize=0x04 \
    -debugcon "file:$debugcon_log" -global isa-debugcon.iobase=0xe9 \
    -d guest_errors,cpu_reset -D "$qemu_debug" >"$log" 2>&1
qemu_status=$?
set -e
cat "$debugcon_log" >> "$log"

cat "$log"
if [ "$qemu_status" -eq 33 ]; then
    # isa-debug-exit status 33 is written only by the guest after successful
    # DHCP + DNS + verified HTTPS; serial output is diagnostic, not the oracle.
    echo "QEMU Internet smoke test passed (guest reported verified HTTPS success)."
    exit 0
fi
if [ "$qemu_status" -eq 35 ] && grep -q '\[NETTEST\] FAIL:' "$log"; then
    echo "QEMU Internet smoke test failed." >&2
else
    if [ "$qemu_status" -eq 124 ]; then
        echo "QEMU Internet smoke test timed out after ${timeout_seconds}s." >&2
    else
        echo "QEMU Internet smoke test did not reach a clean pass (QEMU exit $qemu_status)." >&2
    fi
fi
# Keep the key guest-side network diagnostics in the GitHub check annotation as
# well as the raw serial log, so failures can be triaged without a QEMU console.
diagnostics=$(grep -E '\[(NETTEST|TLS|NET|E1000|HAL|KE)\]' "$log" | tail -n 12 | tr '\n' ';' | sed 's/;/; /g')
if [ -n "$diagnostics" ]; then
    printf '::error title=QEMU Internet diagnostics::%s\n' "$diagnostics"
else
    raw_tail=$(tail -n 12 "$log" | tr '\n' ';' | sed 's/;/; /g')
    debug_tail=$(tail -n 8 "$qemu_debug" | tr '\n' ';' | sed 's/;/; /g')
    log_bytes=$(wc -c < "$log" | tr -d ' ')
    printf '::error title=QEMU Internet diagnostics::No tagged guest logs (QEMU exit %s, serial bytes=%s); serial_tail=%s; qemu_debug_tail=%s\n' \
        "$qemu_status" "$log_bytes" "$raw_tail" "$debug_tail"
fi
exit 1

# 02 · The sensor we could ping but couldn't find

## November 29–December 1, 2026 · Registration restored

Crossing TX and RX and sharing ground got the Pi talking to the radio. The collector then needed DNS-SD discovery to find the sensor. Even after IPv6 ping worked, service registration stalled at `ToAdd`.

Tracing exposed a shortage in the cryptography heap. An 8 KiB trial worked, but the problem returned in the combined firmware. A 16 KiB mbedTLS heap restored registration.

**Show** ping succeeding beside the empty service list, then the registration after the fix. [Network investigation, §§1–5](archive/debugging.md#1-uart-and-rcp-compatibility)

## December 25–26 · Discovery failed again

The replacement radio had its own saved state. The collector was running, but the border router had no active Thread dataset. Restoring the lab dataset brought back the leader role and registration service. The sensor still needed a separate attachment check.

**Show** the missing dataset and restored leader status with identifiers hidden. [Replacement radio notes](archive/debugging_compact.md#21-replacement-rcp-prevented-discovery---december-25-26)

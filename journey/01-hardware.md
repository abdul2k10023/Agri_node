# 01 · When the probe stopped charging

## December 4, 2026 · Charging restored

A known capacitor had worked before we changed the timer. Then even that capacitor timed out. Rolling back the firmware did nothing. We slowed the GPIO sequence enough to use a multimeter. The resistor input reached 3.3 V, but SENSE stayed near ground even with the probe unplugged.

Removing Q1 released SENSE. Replacing it restored charging. That isolated the discharge path, though the exact fault remains unknown.

**Show** the two meter readings on the schematic, then the first successful trace. [Bench notes, §§13–31](archive/debugging.md#13-direct-com13-capture-with-a-100-nf-reference-2026-12-04)

## December 4 · The suspiciously perfect reading

Every sample now read 30 µs. The probe was still disconnected. One tick of the old clock lasted about 30.5 µs, so this trace gave us no basis for subtracting a fixed 30 µs from future readings.

**Show** the flat trace beside a single clock tick. [Open-circuit test](archive/debugging.md#33-all-30-us-trace-is-an-open-circuit-baseline-2026-12-04)

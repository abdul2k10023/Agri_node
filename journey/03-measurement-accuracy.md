# 03 · Why soil readings moved

## December 2–6, 2026 · Averages hid the problem

Whole batches shifted together, so filtering outliers missed the swings. We recorded individual samples through six soil, air and water phases. In 32,573 readings there were no capture failures, yet the settled soil means were about 62 and 19 µs. Each run looked stable on its own. Repeating the placement was a different challenge.

**Show** both soil traces on the same axis, with changeovers marked. [Six-phase analysis](archive/debugging.md#52-verified-six-phase-csv-analysis-2026-12-06)

## December 6–12 · Drift remains open

Hardware comparator capture and a 16 MHz timer let us resolve 0.0625 µs steps. Battery operation reportedly reduced noise, yet charge time still climbed in soil while water stayed steadier. We changed the interval from 30 seconds to 20 minutes to investigate whether excitation frequency matters.

Compare drift per hour and per excitation with placement, temperature, medium and supply held constant. Ion migration remains a hypothesis.

**Show** matched water and soil plots with elapsed time and sample counts. [Battery trials and timing changes, §§55–60](archive/debugging.md#55-reduced-noise-with-power-bank-supply-2026-12-06)

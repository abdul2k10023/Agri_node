# Moisture node firmware — C4 component diagram

![Network sampling and button calibration share the probe acquisition component. Pending DATA lives in RAM and calibration references persist in flash.](firmware-components.svg)

[Open the full-size SVG](firmware-components.svg)

| Component | Implementation |
|---|---|
| Application control | [main.c](../firmware/src/main.c) |
| Thread session manager and sensor worker | [thread_comm.c](../firmware/src/thread_comm.c) |
| Calibration and reference storage access | [calibration.c](../firmware/src/calibration.c) |
| Probe acquisition | [moisture.c](../firmware/src/moisture.c) and [moisture_capture.c](../firmware/src/moisture_capture.c) |

**Current network path.** OPEN starts the session. The manager queues its session ID. The worker collects a batch and returns the raw ticks, acquisition status, and session ID. The manager sends DATA and holds the payload for retry until acknowledged or discarded.

**Current calibration path.** A button gesture requests the same acquisition circuit. Calibration averages valid samples and saves the reference. The manager sends CAL after each successful save, retries until CAL_ACK, and includes a complete cached pair in OPEN_ACK.

See [architecture](architecture.md) for hardware pins and queue ownership and [protocol](protocol.md) for packet examples and deadlines.

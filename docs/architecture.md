# Firmware architecture

**Current.** The [firmware block diagram](system-diagram.md) shows the application threads, queues, and hardware boundaries. The application source list is in [CMakeLists.txt](../firmware/CMakeLists.txt), board bindings in [app.overlay](../firmware/app.overlay), and Zephyr/OpenThread options in [prj.conf](../firmware/prj.conf).

| Module | Responsibility |
|---|---|
| [main.c](../firmware/src/main.c) | Load calibration, configure button and LED, initialize communications, then poll about once a second. USB DTR controls console reporting. Network polling continues with the terminal closed. |
| [thread_comm.c](../firmware/src/thread_comm.c) | Register the service, queue received UDP packets, manage the session and deadlines, and encode results. A dedicated worker blocks on sample requests. Each result carries its session ID so polling can discard obsolete work. |
| [moisture.c](../firmware/src/moisture.c) | Serialize whole batches using a mutex shared by the radio and calibration workers. Preserve ten raw tick values. The IQR and percentage helpers are outside the network send path. |
| [moisture_capture.c](../firmware/src/moisture_capture.c) | Drive discharge on P0.24 for 10 ms and release before charging on P0.20. Sense on P0.02/AIN0. TIMER2 at 16 MHz, COMP at VDD/2, and PPI/GPIOTE measure time from charge start to threshold crossing. Timeout is 10,000 µs. |
| [calibration.c](../firmware/src/calibration.c) | Handle gestures and LED feedback, compute reference means, and save them under `moisture/reference_v1`. A spinlock protects the cached pair read during OPEN. |

Measurement runs outside the OpenThread mutex. The radio worker returns the acquisition status and raw samples through a queue. Calibration uses the same sampling function directly and writes settings outside packet handling.

OpenThread uses RAM settings and configured lab network parameters. Calibration uses persistent Zephyr settings backed by NVS. A reboot therefore loses the application session and pending DATA while allowing the reference pair to be reloaded. For earlier SRP registration and heap investigations, see the [debugging timeline](../debugging_compact.md).

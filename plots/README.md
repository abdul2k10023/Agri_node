# Sensor plots

Open `sensor-readings.html` in a browser. From the repository root in PowerShell:

```powershell
Start-Process .\plots\sensor-readings.html
```

The interactive plot contains 307 logged readings from 4 December 2026,
18:47–23:57 CET. Select charging time or relative moisture and select an
individual session or all sessions. Hover over points for values. Session
changes are marked, and gaps are not interpolated. This is a snapshot, not a
live connection. Internet access is needed to load the pinned chart component.

The source log, parsed readings and editable visualization are saved in
`artifacts/sensor-log-2026-12-04/`. Firmware and Pi service settings were not
changed to create this plot.

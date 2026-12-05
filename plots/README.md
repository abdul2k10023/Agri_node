# Sensor plots

For fresh data, double-click `start-sensor-data.cmd` in this folder. It starts
a local Python server, opens the latest-data chart, and downloads the current
Pi log automatically. Click **Refresh from Pi** to download again. Keep the
launcher window open; close it or press Ctrl+C to stop the server.

Opening `sensor-data.html` directly cannot start SSH: browsers block that.
Use the launcher first. The original `sensor-readings.html` remains a snapshot.
The new chart works without an internet connection and has hover values,
node selection, and charging-time / moisture selection.

Requirements: Python 3 and the OpenSSH `ssh` command. Defaults are
`abdul@192.168.178.30`, key `~/.ssh/pi_zero2`, and remote log
`/home/abdul/sensor_collector.log`. The key must already have SSH access.
Only the current log is fetched, not rotated backups. Downloads are saved in
`artifacts/sensor-log-latest/`; the Pi log is not modified.

From PowerShell (or Linux with `python3`), the equivalent command is:

```powershell
.\.venv\Scripts\python.exe .\scripts\fetch_sensor_data.py
```

Optional arguments: `--host user@address --key path/to/key --port 8765`.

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

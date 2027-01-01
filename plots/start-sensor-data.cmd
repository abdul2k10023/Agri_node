@echo off
cd /d "%~dp0.."
if exist ".venv\Scripts\python.exe" (
  ".venv\Scripts\python.exe" scripts\fetch_sensor_data.py
) else (
  py -3 scripts\fetch_sensor_data.py
)
pause

"""Save USB sensor output as a full timestamped log and raw-reading CSV."""
import argparse
import csv
from datetime import datetime
from decimal import Decimal
from pathlib import Path
import re
import sys

READING = re.compile(r'^uptime=(\d+) ms sample=(\d+) elapsed_us=(-?\d+(?:\.\d{1,4})?)(?: medium=(SOIL|DRY|WATER))?\s*$')


def parse_reading(line):
    match = READING.fullmatch(line)
    return (int(match[1]), int(match[2]), Decimal(match[3]), match[4] or '') if match else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', required=True, help='COM13 or /dev/ttyACM0')
    parser.add_argument('--baud', type=int, default=115200)
    parser.add_argument('--output-dir', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'logs/serial')
    args = parser.parse_args()
    try:
        import serial
    except ImportError:
        parser.exit(1, 'pySerial required: python -m pip install pyserial\n')
    args.output_dir.mkdir(parents=True, exist_ok=True)
    stamp = datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    raw_path = args.output_dir / f'sensor-{stamp}.log'
    csv_path = args.output_dir / f'sensor-{stamp}.csv'
    print(f'Log: {raw_path}\nCSV: {csv_path}\nCtrl+C to stop; close other serial monitors first.')
    port = serial.Serial(port=None, baudrate=args.baud, timeout=1)
    port.port = args.port
    port.dtr = True
    pending = b''
    try:
        port.open()
        with raw_path.open('x', encoding='utf-8', buffering=1) as raw, \
                csv_path.open('x', encoding='utf-8', newline='') as csv_file:
            writer = csv.writer(csv_file)
            writer.writerow(['received_at', 'uptime_ms', 'sample', 'elapsed_us', 'medium'])
            csv_file.flush()
            try:
                while True:
                    pending += port.read(port.in_waiting or 1)
                    while b'\n' in pending:
                        data, pending = pending.split(b'\n', 1)
                        line = data.decode('utf-8', errors='replace').rstrip('\r')
                        received = datetime.now().astimezone().isoformat(timespec='milliseconds')
                        raw.write(f'{received} {line}\n')
                        print(line, flush=True)
                        reading = parse_reading(line)
                        if reading is not None:
                            writer.writerow([received, *reading])
                            csv_file.flush()
            finally:
                if pending:
                    raw.write(f'{datetime.now().astimezone().isoformat()} [partial] '
                              + pending.decode('utf-8', errors='replace') + '\n')
    except KeyboardInterrupt:
        print('\nCapture stopped; files saved.')
    except (serial.SerialException, OSError) as error:
        print(f'Capture stopped: {error}', file=sys.stderr)
        return 1
    finally:
        port.close()
    return 0


if __name__ == '__main__':
    sys.exit(main())

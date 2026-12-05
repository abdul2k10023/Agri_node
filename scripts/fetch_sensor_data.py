"""Serve the latest Pi log locally. Uses Python's standard library and OpenSSH."""

import argparse
import json
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import re
import subprocess
import webbrowser

ROOT = Path(__file__).resolve().parents[1]
PATTERN = re.compile(
    r"^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d,\d+) DATA "
    r"version=2 node=(\S+) session=(\d+) seq=(\d+) status=(-?\d+) "
    r"average_us=(-?\d+|NA) moisture_pct=(-?\d+|NA)"
)


def parse_log(text):
    rows = []
    for line in text.splitlines():
        match = PATTERN.search(line)
        if match:
            stamp, node, session, seq, status, average, percent = match.groups()
            rows.append(dict(time=stamp, node=node, session=session, seq=int(seq),
                             status=int(status), average_us=None if average == 'NA' else int(average),
                             moisture_pct=None if percent == 'NA' else int(percent)))
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', default='abdul@192.168.178.30')
    parser.add_argument('--key', type=Path, default=Path.home() / '.ssh/pi_zero2')
    parser.add_argument('--port', type=int, default=8765)
    args = parser.parse_args()
    output = ROOT / 'artifacts/sensor-log-latest'

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.headers.get('Host') != f'127.0.0.1:{args.port}':
                self.send_error(403)
                return
            if self.path == '/':
                self.reply(200, 'text/html', (ROOT / 'plots/sensor-data.html').read_bytes())
            elif self.path == '/data':
                try:
                    result = subprocess.run(
                        ['ssh', '-i', str(args.key), '-o', 'BatchMode=yes',
                         '-o', 'ConnectTimeout=10', args.host,
                         'cat /home/abdul/sensor_collector.log'],
                        capture_output=True, timeout=30, check=True,
                    )
                    text = result.stdout.decode('utf-8', errors='replace')
                    rows = parse_log(text)
                    output.mkdir(parents=True, exist_ok=True)
                    (output / 'sensor_collector.log').write_text(text, encoding='utf-8')
                    (output / 'readings.json').write_text(json.dumps(rows, indent=2), encoding='utf-8')
                    self.reply(200, 'application/json', json.dumps(dict(rows=rows)).encode())
                except (OSError, subprocess.SubprocessError) as error:
                    detail = error.stderr.decode('utf-8', errors='replace') if isinstance(error, subprocess.CalledProcessError) else str(error)
                    self.reply(502, 'application/json', json.dumps(dict(error=detail)).encode())
            else:
                self.send_error(404)

        def reply(self, status, content_type, body):
            self.send_response(status)
            self.send_header('Content-Type', content_type + '; charset=utf-8')
            self.send_header('Cache-Control', 'no-store')
            self.send_header('X-Content-Type-Options', 'nosniff')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    with HTTPServer(('127.0.0.1', args.port), Handler) as server:
        url = f'http://127.0.0.1:{args.port}/'
        print(f'{url} — close this window or press Ctrl+C to stop.')
        webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == '__main__':
    main()

# Raspberry Pi sensor collector

This Pi-side application is separate from the RCP firmware. It matches the
`nrf_moisture_node` firmware at commit `28c139e`: DNS-SD discovery, OPEN/OPEN_ACK,
five raw charge times every five minutes, and DATA_ACK. It also accepts the old
multicast DISCOVER message used by the `sensor_node` experiment.

On the Pi:

```bash
sudo apt-get install python3-zeroconf
python3 -u ~/sensor_collector.py 2>&1 | tee -a ~/sensor_collector.log
```

Copy `sensor_collector.py` to the home directory first, backing up an existing
version. Stop any old collector before restarting: two instances cannot share
UDP port 4242. There is no systemd service or automatic restart in this change.

Defaults: Thread interface `wpan0`, mDNS uplink `wlan0`, UDP port 4242. Override
with `--interface` and `--discovery-interface` if needed. DNS-SD browses
`_moisture._udp.local.` on the uplink through OTBR's SRP advertising proxy; it
does not infer sensor addresses from multicast traffic. IPv6 OMR or mesh-local
addresses are resolved and used for unicast OPEN, DATA and ACK. Version TXT must
be `1` and the service instance must be `moist-<16 lowercase hexadecimal digits>`.
OTBR must be running, its SRP server/advertising proxy enabled, and the sensor
must already be attached to the same Thread network. No Thread dataset is
created or changed by this collector.

The same UDP socket/port is kept for OPEN and ACK. Unanswered OPEN requests are
retried every five seconds with the same request ID. Multiple advertised IPv6
addresses are tried after three unsuccessful attempts. A missing OPEN_ACK is
recovered by repeating OPEN. Two missing reporting intervals plus a margin
(11 minutes) trigger reopening; normal five-minute reporting does not trigger
extra OPEN requests. DNS-SD addresses are periodically resolved again. Up to 64
nodes are tracked; each session/sequence is independent. Duplicate DATA is
acknowledged again without logging a second reading. Samples of `-1` and negative
sensor status are retained. Malformed/range-invalid packets are ignored.

There is no application authentication, calibration or averaging. Session IDs
correlate packets but do not authenticate a sensor. Ctrl+C stops the collector
and closes discovery/UDP sockets. Logs are appended by tee; configure log
rotation separately for a long-running deployment.

Protocol tests use fake sockets and do not contact sensors or alter the network:

```bash
python3 -m unittest discover -s pi_collector -v
```

Tests validate discovery-to-OPEN behaviour, retries, acknowledgements,
duplicates, session recovery, invalid values, multiple nodes and legacy support.
Actual sensor discovery and end-to-end readings still require a connected,
properly provisioned sensor running the compatible firmware.

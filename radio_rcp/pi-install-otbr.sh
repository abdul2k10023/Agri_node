#!/usr/bin/env bash
# Run with sudo on the Pi. Installs only prebuilt packages/images; never builds.
set -euo pipefail
[[ $EUID -eq 0 ]] || { echo 'Run with sudo on the Pi.' >&2; exit 1; }
[[ $(uname -m) == aarch64 ]] || { echo 'Expected 64-bit ARM Linux.' >&2; exit 1; }
[[ -c /dev/ttyAMA0 && -c /dev/net/tun ]] || {
    echo 'Configure/reboot the GPIO UART and enable TUN first.' >&2; exit 1;
}
ip link show wlan0 >/dev/null
if ! command -v docker >/dev/null; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    apt-get install -y --no-install-recommends docker.io ca-certificates
fi
systemctl enable --now docker
if docker container inspect otbr >/dev/null 2>&1; then
    echo 'Container otbr already exists; inspect it rather than overwriting it.' >&2
    exit 1
fi
image_tag=openthread/border-router:latest
if ! docker image inspect "$image_tag" >/dev/null 2>&1; then
    docker pull "$image_tag"
fi
image=$(docker image inspect --format '{{index .RepoDigests 0}}' "$image_tag")
[[ $image == openthread/border-router@sha256:* ]] || {
    echo 'Official OTBR image digest not found.' >&2; exit 1;
}
[[ $(docker image inspect --format '{{.Architecture}}' "$image") == arm64 ]] || {
    echo 'Expected an ARM64 OTBR image.' >&2; exit 1;
}

backup=$(mktemp -d /var/backups/moist-node-otbr.XXXXXXXX)
for file in /etc/sysctl.d/60-moist-node-otbr.conf /etc/otbr/docker.env /etc/otbr/image; do
    if [[ -f $file ]]; then cp -a -- "$file" "$backup/$(basename -- "$file")"; fi
done
sysctl net.ipv4.ip_forward net.ipv6.conf.all.forwarding \
    net.ipv6.conf.wlan0.accept_ra net.ipv6.conf.wlan0.accept_ra_rt_info_max_plen \
    > "$backup/sysctl-before.txt"
cat > /etc/sysctl.d/60-moist-node-otbr.conf <<'SYSCTL'
# OTBR host forwarding; preserve IPv6 router advertisements on the Wi-Fi uplink.
net.ipv6.conf.wlan0.accept_ra = 2
net.ipv6.conf.wlan0.accept_ra_rt_info_max_plen = 64
net.ipv6.conf.all.forwarding = 1
net.ipv4.ip_forward = 1
SYSCTL
sysctl -p /etc/sysctl.d/60-moist-node-otbr.conf
install -d -m 755 /etc/otbr
install -d -m 700 /var/lib/otbr
cat > /etc/otbr/docker.env <<'ENV'
OT_RCP_DEVICE=spinel+hdlc+uart:///dev/ttyAMA0?uart-baudrate=115200
OT_INFRA_IF=wlan0
OT_THREAD_IF=wpan0
OT_LOG_LEVEL=4
ENV
printf '%s\n' "$image" > /etc/otbr/image
docker run --name otbr --detach --network host --cap-add NET_ADMIN \
    --device /dev/ttyAMA0 --device /dev/net/tun \
    --volume /var/lib/otbr:/data --env-file /etc/otbr/docker.env \
    --log-opt max-size=5m --log-opt max-file=2 --restart unless-stopped "$image"
printf 'Image: %s\nBackup: %s\n' "$image" "$backup"
echo 'OTBR installed. Check docker logs otbr and docker exec otbr ot-ctl state.'
echo 'No Thread dataset was created and no reboot was performed.'

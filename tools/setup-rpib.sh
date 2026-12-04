#!/bin/sh
set -eu

if [ "$(id -u)" != 0 ]; then
    echo 'Run this script with sudo on rpiB.' >&2
    exit 2
fi
if ! ip -o -4 addr show | awk '$4 ~ /^10\.0\.12\.138\// { found=1 } END { exit !found }'; then
    echo 'Expected this Pi to own 10.0.12.138.' >&2
    exit 2
fi
if [ "$(systemctl show -p LoadState --value bluetooth.service)" != loaded ]; then
    echo 'Install BlueZ (bluetooth.service is missing) and retry.' >&2
    exit 2
fi

cat > /etc/udev/rules.d/99-cardputer-console.rules <<'EOF'
SUBSYSTEM=="tty", KERNEL=="ttyACM[0-9]*", ENV{ID_VENDOR_ID}=="303a", ENV{ID_MODEL_ID}=="1001", ENV{ID_SERIAL_SHORT}=="B8:1F:3F:6F:55:64", TAG+="systemd", ENV{SYSTEMD_WANTS}+="serial-getty@%k.service"
EOF
udevadm control --reload-rules
for device in /dev/ttyACM*; do
    [ -c "$device" ] || continue
    if udevadm info --query=property --name="$device" | grep -Fxq 'ID_SERIAL_SHORT=B8:1F:3F:6F:55:64'; then
        systemctl start "serial-getty@${device##*/}.service"
    fi
done

install -d -m 755 /usr/local/libexec
cat > /usr/local/libexec/rpib-bluetooth-ip <<'EOF'
#!/bin/sh
set -eu
address=$(ip -o -4 route get 1.1.1.1 2>/dev/null | awk '{for (i=1; i<NF; ++i) if ($i=="src") { print $(i+1); exit }}')
if [ -z "$address" ]; then
    address=$(ip -o -4 addr show scope global | awk 'NR==1 {sub(/\/.*/, "", $4); print $4}')
fi
alias=rpiB
[ -z "$address" ] || alias="rpiB $address"
adapter=$(busctl --system --no-pager tree --list org.bluez | awk '/^\/org\/bluez\/hci[0-9]+$/ {print; exit}')
[ -n "$adapter" ] || { echo 'No BlueZ adapter is ready.' >&2; exit 1; }
busctl --system set-property org.bluez "$adapter" org.bluez.Adapter1 Powered b true
busctl --system set-property org.bluez "$adapter" org.bluez.Adapter1 Alias s "$alias"
busctl --system set-property org.bluez "$adapter" org.bluez.Adapter1 DiscoverableTimeout u 0
busctl --system set-property org.bluez "$adapter" org.bluez.Adapter1 Discoverable b true
busctl --system get-property org.bluez "$adapter" org.bluez.Adapter1 Alias
EOF
chmod 755 /usr/local/libexec/rpib-bluetooth-ip

cat > /etc/systemd/system/rpib-bluetooth-ip.service <<'EOF'
[Unit]
Description=Advertise the rpiB IPv4 address in its Bluetooth name
Requires=bluetooth.service
After=bluetooth.service

[Service]
Type=oneshot
ExecStart=/usr/local/libexec/rpib-bluetooth-ip
EOF
cat > /etc/systemd/system/rpib-bluetooth-ip.timer <<'EOF'
[Unit]
Description=Refresh the rpiB Bluetooth name after boot and IP changes

[Timer]
OnBootSec=15s
OnUnitActiveSec=1min
AccuracySec=5s

[Install]
WantedBy=timers.target
EOF
systemctl daemon-reload
if [ "$(systemctl show -p LoadState --value hciuart.service)" = loaded ]; then
    systemctl start hciuart.service
fi
systemctl enable --now bluetooth.service rpib-bluetooth-ip.timer
systemctl start rpib-bluetooth-ip.service
systemctl is-enabled rpib-bluetooth-ip.timer

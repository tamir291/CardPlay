#!/bin/sh
set -eu

if [ "$(id -u)" != 0 ] || [ "$#" != 1 ]; then
    echo "Usage: sudo sh $0 /dev/serial/by-id/<Cardputer>" >&2
    exit 2
fi

case "$1" in
    /dev/serial/by-id/*) ;;
    *) echo "Select the Cardputer link under /dev/serial/by-id." >&2; exit 2 ;;
esac

device=$(readlink -e -- "$1")
case "$device" in
    /dev/ttyACM[0-9]*) ;;
    *) echo "Expected a connected USB ACM device." >&2; exit 2 ;;
esac
serial=$(udevadm info --query=property --name="$device" | sed -n 's/^ID_SERIAL=//p')
case "$serial" in
    ''|*[!a-zA-Z0-9_.:-]*) echo "No supported USB ID_SERIAL on $device." >&2; exit 2 ;;
esac

printf 'SUBSYSTEM=="tty", KERNEL=="ttyACM[0-9]*", ENV{ID_SERIAL}=="%s", TAG+="systemd", ENV{SYSTEMD_WANTS}+="serial-getty@%%k.service"\n' "$serial" \
    > /etc/udev/rules.d/99-cardputer-console.rules
udevadm control --reload-rules
# SYSTEMD_WANTS applies on new device activation. Start the already attached console now.
systemctl start "serial-getty@${device##*/}.service"

#!/bin/bash
set -eu
cd "$(dirname "$(realpath "$0")")"
if systemctl --user is-active --quiet cardplay-live.service; then
    systemctl --user stop cardplay-live.service
fi
if [[ "${1:-}" == "--portal" || "${1:-}" == "--share-desktop" ]]; then
    exec python3 -u station.py --share-desktop
fi
if [[ "${1:-}" == "--desktop" ]]; then
    exec python3 -u station.py
fi
if ! xwininfo -root -tree | grep '"Rain World": ("steam_app_312520"' >/dev/null; then
    steam -applaunch 312520 >steam.log 2>&1 &
fi
echo 'Ожидаю окно Rain World…'
for ((i=0;i<180;i++)); do
    id=$(xwininfo -root -tree | awk '/"Rain World": \("steam_app_312520"/{print $1;exit}')
    if [[ -n "$id" ]]; then
        wmctrl -ia "$id" || true
        sleep 1
        if xwininfo -id "$id" | grep -q IsViewable; then
            exec python3 -u station.py
        fi
    fi
    sleep 1
done
echo 'Не нашёл окно. Запусти игру и используй ./start.sh --portal'
exit 1

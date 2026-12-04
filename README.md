# Cardputer ADV console

Build with PlatformIO using `pio run -e sbc-console`. The app-only image starts in the USB terminal. Use Opt+Del to open the menu for UART or Wi-Fi address discovery. Wi-Fi discovery uses the network saved by the OTA launcher.

On Linux or Raspberry Pi, attach the Cardputer, locate it with `ls -l /dev/serial/by-id/` and run `sudo sh tools/enable-pi-console.sh /dev/serial/by-id/DEVICE` once. The host supplies the login prompt and checks the account credentials. After logging in on a Pi, Fn+I fills the command line with a model and IP query. Press Enter to run it.

The included binary is the application for the existing OTA partition layout. It is not a complete flash image.

For SSH, open the menu with Opt+Del and press 4. Enter a hostname (including a .local name) or IPv4 address and username. Compare the first-use SHA256 fingerprint with the server host key before confirming. Enter your SSH password. The most recent hostname, username, and host key are saved. The password stays in memory only for authentication. The destination must already run an SSH server. USB Ethernet support is pending.


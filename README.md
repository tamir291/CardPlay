# Cardputer ADV console

Build with PlatformIO using `pio run -e sbc-console`. The app-only image starts in the USB terminal. Use Opt+Del to open the menu for UART or Wi-Fi address discovery. Wi-Fi discovery uses the network saved by the OTA launcher.

On Linux or Raspberry Pi, attach the Cardputer, locate it with `ls -l /dev/serial/by-id/` and run `sudo sh tools/enable-pi-console.sh /dev/serial/by-id/DEVICE` once. The host supplies the login prompt and checks the account credentials. After logging in on a Pi, Fn+I fills the command line with a model and IP query. Press Enter to run it.

The included binary is the application for the existing OTA partition layout. It is not a complete flash image.

For SSH, open the menu with Opt+Del and press 4. Enter a hostname (including a `.local` name) or IPv4 address and username. Compare the first-use SHA256 fingerprint with the server host key before confirming. Enter your SSH password. The most recent hostname, username, and host key are saved. The password stays in memory only for authentication.

## Verify the connection

- **Linux or Raspberry Pi over USB.** Reconnect the ADV after provisioning the host and confirm that a `login:` prompt appears. Sign in and run `hostname`. If the screen stays on `USB | waiting for login`, resolve the stable `/dev/serial/by-id/` link with `readlink -f`, then check `systemctl status serial-getty@ttyACM0.service`, substituting the resulting device name.
- **Linux or Raspberry Pi over Wi-Fi.** The host needs an active SSH server. Compare the fingerprint with `ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub`, or use the corresponding `.pub` file for the key algorithm shown by the client. After login, run `hostname` and `ip -br address`.
- **Windows over Wi-Fi.** Enable [OpenSSH Server](https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_install_firstuse) and confirm that the account can sign in. Use `ssh-keygen -lf C:\ProgramData\ssh\ssh_host_ed25519_key.pub` on the host to compare the fingerprint. Run `hostname` and `ipconfig` in the ADV session. Windows USB serial enumeration alone does not provide a login service.

## USB Ethernet

Build the experimental `sbc-console-usb-ethernet` target to try a CDC-ECM adapter on an Ethernet network with DHCP. Open the menu with Opt+Del and press 5 for SSH by IPv4 over the adapter. The ADV switches its USB port to host mode and turns off Wi-Fi. Press Q in the menu to return to the OTA launcher and restore the usual USB mode. This build has passed compilation and linking. Adapter enumeration, DHCP, and SSH over the cable still need a hardware test. Other USB Ethernet classes, such as NCM and RNDIS, need their own drivers.

## rpiB setup

Run `sudo sh tools/setup-rpib.sh` on the Pi at `10.0.12.138`. This registers the ADV for USB login prompts and enables a timer that advertises the Pi's current IPv4 address in the Bluetooth alias `rpiB <IP>`. The script starts the services immediately without rebooting.


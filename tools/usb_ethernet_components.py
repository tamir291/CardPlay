"""Build the pinned Espressif USB ECM components with Arduino's ESP-IDF SDK."""

from pathlib import Path
import subprocess

Import("env")

roots = {
    "components/usb/iot_usbh_cdc": (".", "include", "private_include"),
    "components/usb/iot_usbh_ecm": ("include", "priv_include"),
    "components/iot_eth": ("include", "interface"),
}
revision = "73fc64f54d0204b3a74d7098ff579d5601a65efc"
checkout = Path(env.subst("$PROJECT_DIR")) / ".pio" / f"esp-iot-solution-{revision[:12]}"

if not all((checkout / root / "CMakeLists.txt").is_file() for root in roots):
    checkout.mkdir(parents=True, exist_ok=True)
    subprocess.run(["git", "init", str(checkout)], check=True)
    prefix = ["git", "-C", str(checkout)]
    subprocess.run(prefix + ["sparse-checkout", "set", *roots], check=True)
    subprocess.run(prefix + ["fetch", "--depth", "1", "--filter=blob:none",
                             "https://github.com/espressif/esp-iot-solution.git", revision], check=True)
    subprocess.run(prefix + ["checkout", "--detach", "FETCH_HEAD"], check=True)

env.Append(CPPPATH=[str(checkout / root / include)
                    for root, includes in roots.items() for include in includes])
env.Append(CPPDEFINES=[("CONFIG_USBH_TASK_CORE_ID", 0), ("CONFIG_USBH_TASK_BASE_PRIORITY", 5),
                       ("CONFIG_USBH_CDC_CONTROL_TRANSFER_BUFFER_SIZE", 256),
                       ("CONFIG_USBH_CDC_IN_EP_RETRY_COUNT", 3)])
for name, version in (("IOT_USBH_CDC", (3, 1, 1)), ("IOT_USBH_ECM", (0, 4, 0)),
                      ("IOT_ETH", (1, 1, 0))):
    env.Append(CPPDEFINES=[(f"{name}_VER_{part}", value)
                           for part, value in zip(("MAJOR", "MINOR", "PATCH"), version)])

for root in roots:
    env.BuildSources(f"$BUILD_DIR/{Path(root).name}", str(checkout / root),
                     ["+<*.c>", "-<*/>", "-<iot_eth_netif_glue.c>"])

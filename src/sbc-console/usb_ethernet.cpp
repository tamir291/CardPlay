#ifdef CARDPUTER_USB_ETHERNET
#include "device.h"
#include "usb_ethernet.h"
#include <Network.h>
#include <WiFi.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <iot_eth.h>
#include <iot_usbh_ecm.h>

namespace {
esp_netif_t *ethernetInterface = nullptr;
bool selected = false;
bool started = false;

const usb_device_match_id_t adapters[] = {
    {
        .match_flags = static_cast<usb_dev_match_flags_t>(USB_DEVICE_ID_MATCH_INT_CLASS |
                                                           USB_DEVICE_ID_MATCH_INT_SUBCLASS),
        .bInterfaceClass = 0x02,
        .bInterfaceSubClass = 0x06,
    },
    {},
};

esp_err_t receiveFrame(iot_eth_handle_t, uint8_t *buffer, size_t length, void *) {
    return esp_netif_receive(ethernetInterface, buffer, length, nullptr);
}

void freeFrame(void *, void *buffer) { free(buffer); }

void onEthernetEvent(void *, esp_event_base_t base, int32_t event, void *data) {
    if (event == IOT_ETH_EVENT_START) esp_netif_action_start(ethernetInterface, base, event, data);
    if (event == IOT_ETH_EVENT_STOP) esp_netif_action_stop(ethernetInterface, base, event, data);
    if (event == IOT_ETH_EVENT_CONNECTED) {
        uint8_t mac[6]{};
        if (iot_eth_get_addr(*static_cast<iot_eth_handle_t *>(data), mac) == ESP_OK) {
            esp_netif_set_mac(ethernetInterface, mac);
        }
        esp_netif_action_connected(ethernetInterface, base, event, data);
    }
    if (event == IOT_ETH_EVENT_DISCONNECTED) esp_netif_action_disconnected(ethernetInterface, base, event, data);
}

bool startAdapter() {
    if (!Network.begin()) return false;
    WiFi.mode(WIFI_OFF);
    Serial.end();
    const usbh_cdc_driver_config_t cdc = {4096, 5, 0, false};
    if (usbh_cdc_driver_install(&cdc) != ESP_OK) return false;

    const esp_netif_inherent_config_t base = ESP_NETIF_INHERENT_DEFAULT_ETH();
    const esp_netif_config_t netifConfig = {
        .base = &base,
        .driver = nullptr,
        .stack = ESP_NETIF_NETSTACK_DEFAULT_ETH,
    };
    ethernetInterface = esp_netif_new(&netifConfig);
    if (!ethernetInterface) return false;

    const iot_usbh_ecm_config_t ecm = {adapters};
    iot_eth_driver_t *driver = nullptr;
    if (iot_eth_new_usb_ecm(&ecm, &driver) != ESP_OK) return false;
    const iot_eth_config_t config = {.driver = driver, .stack_input = receiveFrame};
    iot_eth_handle_t ethernet = nullptr;
    if (iot_eth_install(&config, &ethernet) != ESP_OK) return false;
    const esp_netif_driver_ifconfig_t transport = {
        .handle = ethernet,
        .transmit = iot_eth_transmit,
        .driver_free_rx_buffer = freeFrame,
    };
    if (esp_netif_set_driver_config(ethernetInterface, &transport) != ESP_OK ||
        esp_event_handler_register(IOT_ETH_EVENT, ESP_EVENT_ANY_ID, onEthernetEvent, nullptr) != ESP_OK) return false;
    return iot_eth_start(ethernet) == ESP_OK;
}
}

bool usbEthernetSelected() { return selected; }

bool connectUsbEthernet() {
    screen("USB Ethernet");
    if (!selected) {
        selected = true;
        started = startAdapter();
    }
    if (!started) return false;
    M5Cardputer.Display.println("Waiting for ECM adapter and DHCP.\nDel cancels.");
    for (uint32_t start = millis(); millis() - start < 15000;) {
        esp_netif_ip_info_t ip{};
        if (esp_netif_is_netif_up(ethernetInterface) && esp_netif_get_ip_info(ethernetInterface, &ip) == ESP_OK && ip.ip.addr) {
            return esp_netif_set_default_netif(ethernetInterface) == ESP_OK;
        }
        if (keyPressed() == '\b') return false;
        delay(25);
    }
    return false;
}
#endif

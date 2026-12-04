#include "device.h"
#include "network_shell.h"
#include "ota_wifi_profile.h"
#include "usb_ethernet.h"
#include <ESPmDNS.h>
#include <WiFi.h>
#include <libssh_esp32.h>
#include <libssh/libssh.h>

namespace {
ssh_session session = nullptr;
ssh_channel channel = nullptr;

class ShellStream : public Stream {
public:
    int available() override { return channel ? max(0, ssh_channel_poll(channel, 0)) : 0; }
    int read() override {
        uint8_t byte;
        return channel && ssh_channel_read_nonblocking(channel, &byte, 1, 0) == 1 ? byte : -1;
    }
    int peek() override { return -1; }
    void flush() override {}
    size_t write(uint8_t byte) override { return write(&byte, 1); }
    size_t write(const uint8_t *bytes, size_t count) override {
        int sent = channel ? ssh_channel_write(channel, bytes, count) : SSH_ERROR;
        return sent > 0 ? sent : 0;
    }
} shell;

char waitKey() {
    for (;;) {
        if (char key = keyPressed()) return key;
        delay(10);
    }
}

bool entry(const char *title, char *value, size_t capacity, bool secret = false) {
    size_t length = strlen(value);
    for (;;) {
        screen(title);
        size_t start = length > 36 ? length - 36 : 0;
        for (size_t i = start; i < length; ++i) M5Cardputer.Display.write(secret ? '*' : value[i]);
        M5Cardputer.Display.println("\nEnter confirm | Del edit");
        char key = waitKey();
        if (key == '\n') return length != 0;
        if (key == '\b' && length) value[--length] = 0;
        else if (key >= 32 && key < 127 && length + 1 < capacity) {
            value[length++] = key;
            value[length] = 0;
        }
    }
}

bool fail(const char *message) {
    closeNetworkShell();
    screen("SSH unavailable");
    M5Cardputer.Display.println(message);
    M5Cardputer.Display.println("Press Enter to return.");
    while (waitKey() != '\n') {}
    return false;
}

String serverFingerprint() {
    ssh_key key = nullptr;
    unsigned char *hash = nullptr;
    size_t length = 0;
    String result;
    if (ssh_get_server_publickey(session, &key) == SSH_OK &&
        ssh_get_publickey_hash(key, SSH_PUBLICKEY_HASH_SHA256, &hash, &length) == SSH_OK) {
        char *fingerprint = ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256, hash, length);
        if (fingerprint) result = fingerprint;
        ssh_string_free_char(fingerprint);
    }
    if (hash) ssh_clean_pubkey_hash(&hash);
    if (key) ssh_key_free(key);
    return result;
}
}

Stream &networkShell() { return shell; }

bool networkShellOpen() { return channel && ssh_channel_is_open(channel) && !ssh_channel_is_eof(channel); }

void closeNetworkShell() {
    if (channel) ssh_channel_free(channel);
    if (session) {
        ssh_disconnect(session);
        ssh_free(session);
    }
    channel = nullptr;
    session = nullptr;
}

bool openNetworkShell(bool wired) {
    Preferences saved;
    if (!saved.begin("console-ssh", false)) return fail("Cannot open SSH settings.");
    char host[64]{}, user[48]{}, password[96]{};
    saved.getString("host").toCharArray(host, sizeof(host));
    saved.getString("user").toCharArray(user, sizeof(user));
    if (!entry("SSH host or IP", host, sizeof(host)) || !entry("SSH username", user, sizeof(user))) return false;

    if (wired) {
#ifdef CARDPUTER_USB_ETHERNET
        if (!connectUsbEthernet()) return fail("No USB Ethernet IPv4 address.");
#else
        return false;
#endif
    } else {
        auto profile = otaWifi::savedNetwork();
        if (!profile.ssid[0]) return fail("Save Wi-Fi in the OTA menu.");
        screen("Connecting Wi-Fi");
        if (WiFi.status() != WL_CONNECTED) {
            WiFi.persistent(false);
            WiFi.mode(WIFI_STA);
            WiFi.begin(profile.ssid, profile.password);
            for (uint32_t start = millis(); WiFi.status() != WL_CONNECTED && millis() - start < 10000;) delay(25);
        }
        if (WiFi.status() != WL_CONNECTED) return fail("Wi-Fi connection failed.");
    }

    String endpoint(host);
    if (!wired && endpoint.endsWith(".local") && MDNS.begin("cardputer-console")) {
        IPAddress ip = MDNS.queryHost(endpoint.substring(0, endpoint.length() - 6), 3000);
        if (ip) endpoint = ip.toString();
        MDNS.end();
    }
    static bool initialized = false;
    if (!initialized) { libssh_begin(); initialized = true; }
    session = ssh_new();
    if (!session) return fail("Cannot allocate SSH session.");
    long timeout = 8;
    if (ssh_options_set(session, SSH_OPTIONS_HOST, endpoint.c_str()) != SSH_OK ||
        ssh_options_set(session, SSH_OPTIONS_USER, user) != SSH_OK ||
        ssh_options_set(session, SSH_OPTIONS_TIMEOUT, &timeout) != SSH_OK ||
        ssh_connect(session) != SSH_OK) return fail("Connection to SSH port 22 failed.");

    const String fingerprint = serverFingerprint();
    if (fingerprint.isEmpty()) return fail("No server key fingerprint.");
    if (saved.getString("host") == host && !saved.getString("key").isEmpty()) {
        if (saved.getString("key") != fingerprint) return fail("SSH host key changed.");
    } else {
        screen("Verify SSH host key");
        M5Cardputer.Display.setTextWrap(true);
        M5Cardputer.Display.println(fingerprint);
        M5Cardputer.Display.println("Enter only if it matches. Del cancels.");
        M5Cardputer.Display.setTextWrap(false);
        if (waitKey() != '\n') { closeNetworkShell(); return false; }
    }
    if (!entry("SSH password", password, sizeof(password), true)) { closeNetworkShell(); return false; }
    int auth = ssh_userauth_password(session, nullptr, password);
    for (volatile char &byte : password) byte = 0;
    if (auth != SSH_AUTH_SUCCESS) return fail("Password login was rejected.");
    channel = ssh_channel_new(session);
    if (!channel || ssh_channel_open_session(channel) != SSH_OK ||
        ssh_channel_request_pty_size(channel, "xterm", 40, 13) != SSH_OK ||
        ssh_channel_request_shell(channel) != SSH_OK) return fail("Server refused the terminal.");
    saved.putString("host", host);
    saved.putString("user", user);
    saved.putString("key", fingerprint);
    return true;
}

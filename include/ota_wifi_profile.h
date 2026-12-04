#pragma once
#include <Preferences.h>

namespace otaWifi {
constexpr char wifiStore[] = "cpadv-wifi";
constexpr char wifiKey[] = "network";
struct SavedNetwork {
    char ssid[33];
    char password[65];
};
inline SavedNetwork savedNetwork() {
    SavedNetwork network{};
    Preferences prefs;
    if (prefs.begin(wifiStore,true)) prefs.getBytes(wifiKey,&network,sizeof network);
    network.ssid[32]=0;
    network.password[64]=0;
    return network;
}
}

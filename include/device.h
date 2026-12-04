#pragma once
#include <M5Cardputer.h>
#include <Preferences.h>
#include <esp_ota_ops.h>

inline void screen(const char *title) {
    auto &display = M5Cardputer.Display;
    display.fillScreen(TFT_BLACK);
    display.setTextSize(2);
    display.setTextColor(TFT_CYAN);
    display.setCursor(4, 4);
    display.println(title);
    display.setTextSize(1);
    display.setTextColor(TFT_WHITE);
}

inline char keyPressed() {
    M5Cardputer.update();
    if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) return 0;
    auto keys = M5Cardputer.Keyboard.keysState();
    if (keys.enter) return '\n';
    if (keys.del) return '\b';
    return keys.word.empty() ? 0 : keys.word.front();
}

inline const esp_partition_t *factoryApp() {
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
}

inline void restoreDisplayRotation() {
    Preferences display;
    const bool saved = display.begin("cpadv-display", true);
    M5Cardputer.Display.setRotation(saved ? display.getUChar("rotation", 0) : 0);
}

inline void rotateDisplay() {
    auto &display = M5Cardputer.Display;
    uint8_t rotation = display.getRotation() == 0 ? 2 : 0;
    display.setRotation(rotation);
    Preferences settings;
    if (settings.begin("cpadv-display", false)) settings.putUChar("rotation", rotation);
}

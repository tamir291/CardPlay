#include "device.h"
#include "terminal.h"
#include "lan.h"
#include "network_shell.h"
#include "usb_ethernet.h"
#include <cctype>

namespace {
Terminal terminal;
M5Canvas frame(&M5Cardputer.Display);
LGFX_Device &lcd=M5Cardputer.Display;
constexpr int banner=16;
constexpr uint16_t background=0x10a4, panel=0x1928, accent=0x7e35;
constexpr uint16_t palette[]={0x6b6d,0xfacb,0x7e35,0xfe93,0x853f,0xe41e,0x6e9c,0xe71c,
                              0x9cf3,0xfbaf,0x9f99,0xff58,0xadff,0xf61f,0x9f5f,0xffff};
constexpr unsigned baud[]={9600,57600,115200,1500000};
int baudIndex=2;
bool menu=true, useUsb=true, usbConnected=false;
bool usbOutputSeen=false;
bool useNetwork=false;
uint32_t lastDraw=0;

void drawMenu() {
#ifdef CARDPUTER_USB_ETHERNET
    if(usbEthernetSelected()) {
        screen("USB Ethernet");
        lcd.println("5  Reconnect SSH\nQ  Restart into OTA");
        return;
    }
#endif
    lcd.fillScreen(background);
    lcd.setTextSize(2);lcd.setTextColor(accent);lcd.setCursor(8,7);lcd.print("SBC Console");
    lcd.setTextSize(1);
    lcd.fillRoundRect(6,31,228,29,4,panel);
    lcd.fillRoundRect(6,64,228,29,4,panel);
    lcd.setTextColor(TFT_WHITE);lcd.setCursor(13,36);lcd.print("1  USB-C   Linux serial login");
    lcd.setCursor(31,49);lcd.print("SBC USB host / ttyACM");
    lcd.setCursor(13,69);lcd.printf("2  UART 3.3V   %lu baud",static_cast<unsigned long>(baud[baudIndex]));
    lcd.setCursor(31,82);lcd.print("TX G13  RX G15  + GND");
    lcd.fillRoundRect(6,97,228,19,4,panel);
    lcd.setCursor(13,103);lcd.print("3  Find IPs     4  Wi-Fi SSH");
    lcd.setTextColor(accent);lcd.setCursor(8,124);
#ifdef CARDPUTER_USB_ETHERNET
    lcd.print("5 USB Ethernet  B baud  Q OTA");
#else
    lcd.print("B baud rate   Q return to OTA");
#endif
}
void drawTerminal() {
    frame.fillSprite(background);
    frame.fillRect(0,0,240,banner,panel);
    frame.fillRect(0,120,240,15,panel);
    frame.setTextColor(accent);frame.setCursor(4,4);
    if(useNetwork)frame.print("Wi-Fi | SSH terminal");
    else if(useUsb) {
        if(!usbConnected)frame.print("USB | connect to Linux or Pi");
        else if(!usbOutputSeen)frame.print("USB | waiting for login");
        else frame.print("USB | serial console");
    }
    else frame.printf("UART | %lu 8N1",static_cast<unsigned long>(baud[baudIndex]));
    if(terminal.offset){frame.setCursor(185,4);frame.printf("[-%d]",terminal.offset);}
    for(int y=0;y<Terminal::rows;++y) {
        const auto *line=terminal.line(y);
        for(int x=0;x<Terminal::cols;++x) {
            if(line[x].glyph==' ')continue;
            frame.setTextColor(palette[line[x].color]);
            frame.setCursor(x*6,banner+y*8);frame.write(static_cast<uint8_t>(line[x].glyph));
        }
    }
    if(!terminal.offset&&terminal.cursorVisible)
        frame.fillRect(terminal.x*6,banner+terminal.y*8+7,5,1,accent);
    frame.setCursor(4,124);frame.setTextColor(accent);
    frame.print("Opt+;/. history  Opt+Del menu");
    frame.pushSprite(0,0);
    terminal.dirty=false;
}
void openPort(bool usb) {
    terminal.reset(); menu=false; useUsb=usb; useNetwork=false;
    usbOutputSeen=false;
    if(!usb){Serial1.setRxBufferSize(8192);Serial1.begin(baud[baudIndex],SERIAL_8N1,15,13);}
    usbConnected=HWCDC::isPlugged();
    drawTerminal();
}
Stream &activePort() {
    if(useNetwork)return networkShell();
    if(useUsb)return Serial;
    return Serial1;
}
void startSsh(bool wired) {
    if(openNetworkShell(wired)) {
        terminal.reset();menu=false;useNetwork=true;useUsb=false;drawTerminal();
    } else drawMenu();
}
void handleKey() {
    auto &kb=M5Cardputer.Keyboard;
    if(!kb.isChange()||!kb.isPressed())return;
    const auto &key=kb.keysState();
    char ch=key.word.empty()?0:key.word.front();
    if(menu) {
#ifdef CARDPUTER_USB_ETHERNET
        if(ch=='5'){startSsh(true);return;}
        if(usbEthernetSelected()&&ch!='q'&&ch!='Q')return;
#endif
        if(ch=='1'||ch=='2')openPort(ch=='1');
        else if(ch=='3'){openLanDiscovery();drawMenu();}
        else if(ch=='4')startSsh(false);
        else if(ch=='b'||ch=='B'){baudIndex=(baudIndex+1)%4;drawMenu();}
        else if(ch=='q'||ch=='Q')ESP.restart();
        return;
    }
    if(key.opt&&(key.backspace||key.del||key.esc)){
        if(useNetwork)closeNetworkShell();
        else if(!useUsb)Serial1.end();
        menu=true;
        drawMenu();
        return;
    }
    if(key.opt&&(key.up||key.down||ch==';'||ch=='.')){
        terminal.review((key.up||ch==';')?Terminal::rows:-Terminal::rows);
        return;
    }
    if(useUsb&&!usbConnected)return;
    Stream &port=activePort();
    char arrow=key.up?'A':key.down?'B':key.right?'C':key.left?'D':0;
    if(key.fn&&kb.isKeyPressed('i')) {
        port.print("tr -d '\\000' </proc/device-tree/model; echo; hostname -I");
    }else if(arrow) {
        const uint8_t bytes[]={27,uint8_t(terminal.applicationArrows?'O':'['),uint8_t(arrow)};
        port.write(bytes,sizeof bytes);
    }else if(key.enter)port.write('\r');
    else if(key.backspace||key.del)port.write(127);
    else if(key.tab)port.write('\t');
    else if(key.esc)port.write(27);
    else if(key.ctrl&&ch) {
        int c=toupper(static_cast<unsigned char>(ch));
        if(c>='@'&&c<='_')port.write(c&31);
        else if(ch==' ')port.write(uint8_t(0));
    }else if(ch>=32&&ch<127)port.write(ch);
    else return;
    terminal.review(-Terminal::historyRows);
}
}

void setup() {
    M5Cardputer.begin(M5.config(),true);
    restoreDisplayRotation();
    if(auto p=factoryApp())esp_ota_set_boot_partition(p);
    Serial.setRxBufferSize(8192);
    Serial.setTxTimeoutMs(20);
    Serial.begin(115200);
    frame.setColorDepth(8);
    if(!frame.createSprite(240,135)){screen("Display memory");return;}
    frame.setTextWrap(false);
    lcd.setTextWrap(false);
    openPort(true);
}
void loop() {
    M5Cardputer.update();
    handleKey();
    if(!menu) {
        if(useUsb) {
            bool plugged=HWCDC::isPlugged();
            if(usbConnected!=plugged){usbConnected=plugged;usbOutputSeen=false;terminal.dirty=true;}
        }
        Stream &port=activePort();
        for(int i=0;i<2048&&port.available();++i) {
            int byte=port.read();
            if(byte>=0){usbOutputSeen=true;terminal.feed(byte);}
        }
        if(terminal.dirty&&millis()-lastDraw>=40){lastDraw=millis();drawTerminal();}
        if(useNetwork&&!networkShellOpen()){
            closeNetworkShell();
            menu=true;
            drawMenu();
        }
    }
    delay(2);
}

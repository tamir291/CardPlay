#include "device.h"
#include "lan.h"
#include "ota_wifi_profile.h"
#include <WiFi.h>
#include <lwip/etharp.h>
#include <lwip/tcpip.h>
#include <algorithm>

namespace {
constexpr uint16_t bg=0x10a4, panel=0x1928, accent=0x7e35;
constexpr int perPage=5;
struct Peer {
    uint32_t ip;
    uint8_t mac[6];
};
struct Inventory {
    Peer peers[256];
    LanRange range{};
    uint32_t self=0, router=0, next=0;
    int count=0;
    bool healthy=false;
    SemaphoreHandle_t ready=nullptr;
} inventory;

uint32_t numeric(IPAddress ip) {
    return (uint32_t(ip[0])<<24)|(uint32_t(ip[1])<<16)|(uint32_t(ip[2])<<8)|ip[3];
}
IPAddress address(uint32_t ip) {return IPAddress(ip>>24,ip>>16,ip>>8,ip);}

// lwIP owns netif and its ARP cache. Read and probe on its TCP/IP thread.
void arpBatch(void *) {
    inventory.healthy=false;
    for (netif *iface=netif_list;iface;iface=iface->next) {
        if (!netif_is_up(iface)||!netif_is_link_up(iface)||
            lwip_ntohl(netif_ip4_addr(iface)->addr)!=inventory.self) continue;
        if(inventory.next==inventory.range.first) etharp_cleanup_netif(iface);
        for (size_t i=0;i<ARP_TABLE_SIZE;++i) {
            ip4_addr_t *ip; netif *owner; eth_addr *mac;
            if (!etharp_get_entry(i,&ip,&owner,&mac)||owner!=iface)continue;
            uint32_t host=lwip_ntohl(ip->addr);
            if(host<inventory.range.first||host>inventory.range.last||host==inventory.self)continue;
            Peer *begin=inventory.peers, *end=begin+inventory.count;
            Peer *entry=std::find_if(begin,end,[host](const Peer &peer){return peer.ip==host;});
            if(entry==end) {
                if(inventory.count==256)continue;
                ++inventory.count;
                entry->ip=host;
            }
            memcpy(entry->mac,mac->addr,6);
        }
        // Keep batches smaller than the ARP cache so dense networks stay visible.
        constexpr unsigned batch=ARP_TABLE_SIZE>4?4:1;
        for(unsigned i=0;i<batch&&inventory.next<=inventory.range.last;++i,++inventory.next) {
            if(inventory.next==inventory.self)continue;
            ip4_addr_t ip;
            ip.addr=lwip_htonl(inventory.next);
            etharp_request(iface,&ip);
        }
        inventory.healthy=true;
        break;
    }
    xSemaphoreGive(inventory.ready);
}
bool collect() {
    if(!inventory.ready||tcpip_callback(arpBatch,nullptr)!=ERR_OK)return false;
    xSemaphoreTake(inventory.ready,portMAX_DELAY);
    return inventory.healthy;
}
void page(const char *title,const char *footer) {
    auto &d=M5Cardputer.Display;
    d.fillScreen(bg);d.fillRect(0,0,240,26,panel);d.fillRect(0,120,240,15,panel);
    d.setTextSize(2);d.setTextColor(accent);d.setCursor(7,5);d.print(title);
    d.setTextSize(1);d.setCursor(6,124);d.print(footer);
    d.setTextColor(TFT_WHITE);d.setCursor(7,37);
}
bool back(char k){return k=='\b';}
enum class Scan { Done, Cancelled, Failed };
Scan prepare() {
    const auto profile=otaWifi::savedNetwork();
    if(!profile.ssid[0]) {
        page("Find IP","Del back");
        M5Cardputer.Display.print("Save Wi-Fi in OTA first.\n\nW: choose network, then Enter to save.");
        return Scan::Failed;
    }
    if(WiFi.status()==WL_CONNECTED)return Scan::Done;
    page("Connecting","Del cancel");
    M5Cardputer.Display.println(profile.ssid);
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.begin(profile.ssid,profile.password);
    uint32_t start=millis();
    while(WiFi.status()!=WL_CONNECTED&&millis()-start<10000) {
        if(back(keyPressed()))return Scan::Cancelled;
        delay(20);
    }
    if(WiFi.status()==WL_CONNECTED)return Scan::Done;
    page("Wi-Fi unavailable","Del back");
    M5Cardputer.Display.print("Check Wi-Fi or change it in OTA.");
    return Scan::Failed;
}
Scan discover() {
    inventory.self=numeric(WiFi.localIP());inventory.router=numeric(WiFi.gatewayIP());
    inventory.range=nearbyAddresses(inventory.self,numeric(WiFi.subnetMask()));
    inventory.count=0;inventory.next=inventory.range.first;
    if(inventory.next>inventory.range.last)return Scan::Failed;
    auto &d=M5Cardputer.Display;
    page("Finding IPs","Del cancel");
    d.printf("Cardputer: %s\n\n",WiFi.localIP().toString().c_str());
    if(inventory.range.limited)d.println("Scanning your /24 only.");
    while(inventory.next<=inventory.range.last) {
        if(back(keyPressed()))return Scan::Cancelled;
        if(!collect())return Scan::Failed;
        d.fillRect(7,88,225,10,bg);d.setCursor(7,88);
        d.printf("Checked %u/%u   Found %d",unsigned(inventory.next-inventory.range.first),
                 unsigned(inventory.range.last-inventory.range.first+1),inventory.count);
        for(int i=0;i<8;++i){if(back(keyPressed()))return Scan::Cancelled;delay(12);}
    }
    if(!collect())return Scan::Failed;
    std::sort(inventory.peers,inventory.peers+inventory.count,[](const Peer &a,const Peer &b){return a.ip<b.ip;});
    return Scan::Done;
}
void showPeers(int offset) {
    auto &d=M5Cardputer.Display;
    page("LAN devices",";/. pages   R rescan   Del back");
    d.setCursor(7,29);
    d.printf("Found %d | %s",inventory.count,address(inventory.self).toString().c_str());
    if(!inventory.count){d.setCursor(7,54);d.print("No neighbours replied.");return;}
    for(int row=0;row<perPage&&offset+row<inventory.count;++row) {
        const auto &p=inventory.peers[offset+row];
        int y=43+row*14;
        if(row%2==0)d.fillRect(3,y-2,234,13,panel);
        d.setCursor(7,y);d.setTextColor(p.ip==inventory.router?accent:TFT_WHITE);
        d.print(address(p.ip).toString());
        d.setCursor(108,y);
        if(p.ip==inventory.router)d.print("Gateway");
        else d.printf("%02X:%02X:%02X:%02X:%02X:%02X",p.mac[0],p.mac[1],p.mac[2],p.mac[3],p.mac[4],p.mac[5]);
    }
}
}

void openLanDiscovery() {
    if(!inventory.ready)inventory.ready=xSemaphoreCreateBinary();
    do {
        const auto connection=prepare();
        if(connection==Scan::Cancelled)break;
        if(connection==Scan::Failed) {
            while(!back(keyPressed()))delay(20);
            break;
        }
        const auto result=discover();
        if(result==Scan::Cancelled)break;
        int offset=0;
        if(result==Scan::Done)showPeers(offset);
        else {page("LAN unavailable","R retry   Del back");M5Cardputer.Display.print("Check IPv4 and your Wi-Fi link.");}
        for(;;) {
            char k=keyPressed();
            if(back(k)){WiFi.mode(WIFI_OFF);return;}
            if(k=='r'||k=='R')break;
            if(result==Scan::Done&&(k==';'||k=='.')) {
                int last=std::max(0,inventory.count-1)/perPage*perPage;
                offset=std::max(0,std::min(last,offset+(k==';'?-perPage:perPage)));
                showPeers(offset);
            }
            delay(10);
        }
    } while(true);
    WiFi.mode(WIFI_OFF);
}

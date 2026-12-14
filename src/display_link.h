#pragma once
#include "../display_key.h"
#include <lwip/sockets.h>

// The CYD joins a private, single-client WPA2 network on the ADV's radio.
// Allow one frame being decoded and one in transit. Drop older input on stalls.
namespace monitor {
WiFiClient link;
bool ready=false, enabled=false;
uint8_t pending=0;
uint32_t tried=0,sent=0,offline=0;
void start(){
  if(!WiFi.softAP(displayName,displayPSK,1,0,1,false,WIFI_AUTH_WPA2_PSK,WIFI_CIPHER_TYPE_CCMP))
    Serial.println("CYD AP failed");
}
void drop(){
  link.stop();
  if(ready)offline=millis();
  ready=false;pending=0;
  dirty=true;
}
void sendFrame(uint8_t *p,uint16_t n){
  if(pending>=2)return;
  // audio has already been copied. Reuse its last two bytes for the header.
  memcpy(p,&n,2);
  // TCP can accept a prefix, especially for frames larger than the send
  // window. Complete that frame before accepting another length header.
  int left=n+2;
  uint32_t t=millis();
  while(left){
    int r=send(link.fd(),p,left,0);
    if(r>0){p+=r;left-=r;}
    else if(r<0&&errno==EAGAIN&&left==n+2)return;
    else if(r>=0||errno!=EAGAIN){drop();return;}
    if(left&&millis()-t>=190){drop();return;}
  }
  ++pending;sent=millis();
}
void poll(){
  if(!ready&&enabled&&millis()-offline>10000){enabled=false;dirty=true;}
  if(link.fd()<0){
    if(millis()-tried<1200)return;
    tried=millis();
    if(!WiFi.softAPgetStationNum()||!link.connect(IPAddress(192,168,4,2),9383,95))return;
    if(link.localIP()!=IPAddress(192,168,4,1)){drop();return;}
    link.setNoDelay(true);
  }
  while(pending&&link.available()){
    if(link.read()!=0x56){drop();return;}
    --pending;
    if(!ready){ready=true;dirty=true;Serial.println("CYD ready");}
  }
  if(!link.connected()||(pending&&millis()-sent>950)){drop();return;}
  if(!pending&&millis()-sent>550){
    uint8_t ping[2];
    sendFrame(ping,0);
  }
}
}

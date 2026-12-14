#include <Arduino.h>
#include <WiFi.h>
#define LGFX_ESP32_2432S028
#include <LGFX_AUTODETECT.hpp>
#include "../../display_key.h"

LGFX screen;
WiFiServer server(9383,1);
WiFiClient adv;
const IPAddress gateway(192,168,4,1);
uint8_t jpg[19400];
uint32_t lastRx, lastVideo, lastTry, report;
unsigned frames;
int view=-1;

void status(int state){
  if(view==state)return;
  view=state;
  screen.fillScreen(0x0862);
  screen.setTextColor(0x67ff);
  screen.setTextSize(2);
  screen.setCursor(17,24);
  screen.print("CARDPLAY   /   CYD");
  screen.fillRect(17,56,286,2,0x2350);
  screen.fillCircle(24,104,5,state==2?0x47f3:0xfdaa);
  screen.setTextColor(0xffff);
  screen.setCursor(40,97);
  screen.print(state==2?"ADV connected":state==1?"Linking...":"Waiting for ADV");
  screen.setCursor(17,154);
  screen.setTextSize(1);
  screen.setTextColor(0xbdf7);
  screen.print(state==2?"On ADV press OPT, then V to stream":"Open CardPlay on your Cardputer ADV");
  screen.setCursor(17,205);
  screen.print("Direct Wi-Fi link    /    320 x 240");
  Serial.printf("CYD state=%d\n",state);
}

void setup(){
  Serial.begin(115200);
  pinMode(0,INPUT_PULLUP);
  bool ok=screen.init();
  screen.setRotation(1);
  screen.setBrightness(190);
  Serial.printf("CYD display=%d %ldx%ld\n",ok,screen.width(),screen.height());
  status(0);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.config(IPAddress(192,168,4,2),gateway,IPAddress(255,255,255,0));
  WiFi.setAutoReconnect(false);
  WiFi.begin(displayName,displayPSK);
  lastTry=millis();
}

bool readAll(uint8_t *p,size_t n){
  uint32_t t=millis();
  while(n){
    int r=adv.read(p,n);
    if(r>0){p+=r;n-=r;}
    else if(!adv.connected()||millis()-t>600)return false;
    else delay(1);
  }
  return true;
}

bool packet(){
  uint16_t n;
  if(!readAll((uint8_t*)&n,2)||n>sizeof(jpg))return false;
  lastRx=millis();
  if(n){
    if(n<4||!readAll(jpg,n)||jpg[0]!=0xff||jpg[1]!=0xd8)return false;
    if(view!=3){
      view=3;
      screen.fillScreen(0);
      frames=0;report=millis();
    }
    if(!screen.drawJpg(jpg,n,0,0,320,240))return false;
    lastVideo=millis();
    if(++frames==1)Serial.printf("CYD JPEG OK full screen bytes=%u\n",n);
    if(lastVideo-report>=5000){
      Serial.printf("CYD fps=%.1f RSSI=%d\n",1000.f*frames/(lastVideo-report),WiFi.RSSI());
      frames=0;report=lastVideo;
    }
  }
  return adv.write(uint8_t(0x56))==1;
}

void loop(){
  static bool button;
  bool now=!digitalRead(0);
  if(now&&!button){
    screen.setRotation(screen.getRotation()==1?3:1);
    view=-1;
    delay(80);
  }
  button=now;
  if(!WiFi.isConnected()){
    if(server){adv.stop();server.end();}
    status(0);
    if(millis()-lastTry>5000){WiFi.reconnect();lastTry=millis();}
    delay(25);return;
  }
  if(!server){server.begin();server.setNoDelay(true);}
  if(!adv.connected()){
    status(1);
    adv=server.accept();
    if(!adv){delay(8);return;}
    if(adv.remoteIP()!=gateway){adv.stop();return;}
    lastRx=millis();
    status(2);
  }
  if(view!=3||millis()-lastVideo>1200)status(2);
  if(adv.available()){
    if(!packet()){Serial.println("CYD invalid or incomplete frame");adv.stop();}
  }else if(millis()-lastRx>3500)adv.stop();
  else delay(1);
}

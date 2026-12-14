#include <M5Cardputer.h>
#include <WiFi.h>
#include <SPI.h>
#include <SD.h>
#include <psa/crypto.h>
#include "pair.h"
#define lcd M5Cardputer.Display
#define kb M5Cardputer.Keyboard
#define speaker M5Cardputer.Speaker
WiFiClient pc;
String cfg[4],ssid[5],pwd[5],pending,entry,notice;
int count=0,net=0,mode=0,page=0,pos=0,nets=0,rotation=0;
bool sound=false,flip=false,dirty=true,waitRelease=false,savePending=false;
uint32_t retry=0,joined=0,seq=0;
#include "display_link.h"
#include "match.h"
uint8_t nonce[12],challenge[8];
// The offline IR screen never uses network frame storage.
union Workspace {uint8_t wire[19400]; IRIndex matcher;} scratch;
#define wire scratch.wire
#define matcher scratch.matcher
int16_t audio[3][1280];
psa_key_id_t key;
const char* modes[]={"Game","Desktop","Steam Big Picture","SSH terminal","TV controller","IR remote","PC media"};
void orient(){
  lcd.setRotation(0);
  rotation=lcd.width()==240?0:1;
  lcd.setRotation(rotation+(flip?2:0));
  lcd.setTextSize(1);
  lcd.setTextWrap(false);
  lcd.fillScreen(TFT_BLACK);
}
void text(int x,int y,const String &s,int color=0xffff,int size=1){
  lcd.setTextSize(size);lcd.setTextColor(color);lcd.setCursor(x,y);lcd.print(s);
}
void banner(String s){
  if(notice==s)return;
  notice=s;lcd.fillScreen(0x0862);
  text(9,12,"CARDPLAY  /  06",0x67ff,2);
  text(9,51,s);text(9,75,ssid[net].substring(0,34),0x9d37);
  text(9,114,"OPT   Quick settings",0x67ff);
}
#include "remote.h"
bool catalog=false,sdOK=false;
// Game fills the panel proportionally. Keep desktop edges visible by default.
bool cropCYD[3]={true,false,false};
void storeNetworks(){
  if(!sdOK)return;
  File f=SD.open("/cp-new.tmp",FILE_WRITE);
  if(!f)return;
  f.println(String(flip));
  for(int j=0;j<count;j++){
    int i=(j+net)%count; f.println(ssid[i]); f.println(pwd[i]);
  }
  f.close();
  SD.remove("/cp-wifi.txt"); SD.rename("/cp-new.tmp","/cp-wifi.txt");
}
String line(File &f){String s=f.readStringUntil('\n');s.replace("\r","");return s;}
void join(const String &name,const String &pass){
  pc.stop();WiFi.disconnect();delay(60);
  WiFi.begin(name.c_str(),pass.c_str());joined=millis();retry=0;
}
void setup(){
  Serial.begin(115200);
  auto config=M5.config();config.internal_imu=false;
  M5Cardputer.begin(config,true);
  orient();lcd.setBrightness(175);
  banner("Starting SD...");
  SPI.begin(40,39,14,12);
  sdOK=SD.begin(12);
  if(sdOK){
    catalog=SD.exists("/cp-ir.dat");
    if(SD.exists("/cp-tv.txt")){File saved=SD.open("/cp-tv.txt");profile=line(saved).toInt();}
    File f=SD.open("/cardplay.txt");
    for(auto &s:cfg)s=line(f);
    f.close();
    if(SD.exists("/cp-wifi.txt")){
      f=SD.open("/cp-wifi.txt");
      flip=line(f)=="1";orient();
      while(f.available()&&count<5){
        String name=line(f),pass=line(f);
        if(name.length()){ssid[count]=name;pwd[count++]=pass;}
      }
      f.close();
    }
  }else Serial.println("ADV SD unavailable");
  if(!cfg[2].length())cfg[2]=defaultStation;
  bool known=false;
  for(int i=0;i<count;i++)if(ssid[i]==cfg[0])known=true;
  if(!known&&count<5&&cfg[0].length()&&cfg[0]!="WIFI_NAME"){ssid[count]=cfg[0];pwd[count++]=cfg[1];}
  psa_key_attributes_t a=PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&a,PSA_KEY_TYPE_AES);
  psa_set_key_usage_flags(&a,PSA_KEY_USAGE_ENCRYPT|PSA_KEY_USAGE_DECRYPT);
  psa_set_key_algorithm(&a,PSA_ALG_GCM);psa_set_key_bits(&a,256);
  if(psa_crypto_init()||psa_import_key(&a,pairing,32,&key)){banner("Crypto error");for(;;)delay(500);}
  WiFi.persistent(false);WiFi.mode(WIFI_STA);WiFi.setSleep(false);
  monitor::start();
  Serial.println("ADV CardPlay 6");
  if(count)join(ssid[0],pwd[0]);
}
void menu(int p){
  page=p;pos=0;dirty=true;waitRelease=true;notice="";
  if(p==2){
    pc.stop();WiFi.scanDelete();banner("Scanning WiFi...");
    nets=WiFi.scanNetworks(false,false);
    if(nets<0)nets=0;
  }
  if(!p)lcd.fillScreen(TFT_BLACK);
}
void drawMenu(){
  lcd.fillScreen(0x0862);
  text(6,5,page==1?"QUICK SETTINGS":page==2?"WI-FI / 2.4 GHz":"PASSWORD",0x67ff);
  text(166,5,WiFi.isConnected()?String(WiFi.RSSI())+" dBm":"offline",0xfdaa);
  if(page==4){
    text(8,24,"RAIN WORLD  /  TWO GRIPS",0xfdaa);
    text(8,40,"WASD + Enter jump / ' throw / P grab");
    text(8,54,"; , . / move  +  Z jump  X throw");
    text(8,68,"C grab   Q pause   Space jump");
    text(8,82,"Fn+Enter confirm   Tab map");
    text(8,97,"Desktop: Fn+WASD mouse   Fn+J/K");
    text(8,118,"OPT to close",0x67ff);return;
  }
  if(page==3){
    text(8,35,pending);text(8,57,String(entry.length())+" characters",0x67ff);
    text(8,83,"Enter: connect + remember");text(8,108,"Del: erase   OPT: cancel");return;
  }
  if(page==2&&!nets)text(8,40,"No networks. OPT to return");
  int start=page==1?0:(pos/5)*5;
  for(int i=start;i<start+5 && (page==1||i<nets);i++){
    int y=19+(i-start)*19;
    if(i==pos)lcd.fillRoundRect(3,y,234,18,4,0x2350);
    String s;
    if(page==1){
      if(i==0)s=String("Mode     < ")+modes[mode]+" >";
      if(i==1)s=sound?"Audio    ON":"Audio    OFF";
      if(i==2)s="Wi-Fi    Scan / Saved";
      if(i==3)s="Display  Rotate 180";
      if(i==4)s=monitor::enabled?(monitor::ready?"CYD      ON  [V]":"CYD      Retry  [V]"):monitor::ready?"CYD      Connect  [V]":"CYD      Offline";
      if(i==4&&monitor::ready&&mode<=2)s+=cropCYD[mode]?"  [F] Crop":"  [F] Full";
    }else{
      String name=WiFi.SSID(i);
      bool saved=false;
      for(int j=0;j<count;j++)if(ssid[j]==name)saved=true;
      s=String(saved?"* ":"  ")+name.substring(0,26)+" "+String(WiFi.RSSI(i));
    }
    text(8,y+5,s,i==pos?0xffff:0xbdf7);
  }
  text(6,120,page==1?"W/S   A/D   Enter   H help   Tab IR":"W/S select   Enter join   * saved",0x67ff);
}
void panel(){
  auto &s=kb.keysState();
  if(dirty){drawMenu();dirty=false;}
  if(page==4)return;
  if(!kb.isPressed()||(page==3&&s.word.empty()&&!s.enter&&!s.del)){waitRelease=false;return;}
  if(waitRelease)return;
  waitRelease=true;dirty=true;
  if(page==3){
    if(s.enter){savePending=true;join(pending,entry);menu(0);}
    else if(s.del&&entry.length())entry.remove(entry.length()-1);
    else for(char c:s.word)if(entry.length()<63)entry+=c;
    return;
  }
  if(page==1&&kb.isKeyPressed('h')){menu(4);return;}
  if(page==1&&s.tab){mode=5;menu(0);return;}
  if(page==1&&catalog&&!s.word.empty()&&s.word[0]>='1'&&s.word[0]<='9'){
    readFav();
    int id=fav.slots[s.word[0]-'1'];
    if(id){profile=id-1;query="";mode=5;menu(0);}return;
  }
  int n=page==1?5:nets;
  if(!n)return;
  if(kb.isKeyPressed('w')||kb.isKeyPressed(';'))pos=(pos+n-1)%n;
  if(kb.isKeyPressed('s')||kb.isKeyPressed('.'))pos=(pos+1)%n;
  if(page==1&&pos==0){
    int step=(kb.isKeyPressed('a')||kb.isKeyPressed(','))?-1:(kb.isKeyPressed('d')||kb.isKeyPressed('/'))?1:0;
    mode=(mode+7+step)%7;
  }
  if(page==1&&mode<=2&&monitor::ready&&kb.isKeyPressed('f')){
    cropCYD[mode]=!cropCYD[mode];monitor::enabled=true;menu(0);return;
  }
  if(page==1&&(kb.isKeyPressed('v')||(s.enter&&pos==4))){
    if(monitor::ready||monitor::enabled){monitor::enabled=!monitor::enabled;menu(0);}
    return;
  }
  if(!s.enter)return;
  if(page==2){
    pending=WiFi.SSID(pos);entry="";
    for(int j=0;j<count;j++)if(ssid[j]==pending){
      if(!s.shift){net=j;join(ssid[j],pwd[j]);menu(0);return;}
    }
    menu(3);return;
  }
  if(pos==0)menu(0);
  else if(pos==1){sound=!sound;if(sound){speaker.begin();speaker.setVolume(100);}else speaker.stop();}
  else if(pos==2)menu(2);
  else if(pos==3){flip=!flip;orient();storeNetworks();}
}
bool receive(uint8_t *p,size_t n){
  uint32_t t=millis();
  while(n){
    int r=pc.read(p,n);
    if(r>0){p+=r;n-=r;}
    else if(!pc.connected()||millis()-t>1200)return false;
    else delay(1);
  }
  return true;
}
bool dial(){
  pc.stop();
  if(!pc.connect(cfg[2].c_str(),9382,350))return false;
  pc.setNoDelay(true);
  esp_fill_random(challenge,8);seq=0;
  return pc.write(challenge,8)==8&&receive(nonce,8);
}
void advance(){memcpy(nonce+8,&seq,4);seq++;}
bool transfer(uint8_t *msg,size_t &len){
  uint8_t out[28];
  advance();
  if(psa_aead_encrypt(key,PSA_ALG_GCM,nonce,12,challenge,8,msg,12,out,28,&len)||pc.write(out,len)!=len)return false;
  uint16_t n=0;
  if(!receive((uint8_t*)&n,2)||n<18||n>sizeof(wire)||!receive(wire,n))return false;
  advance();
  return !psa_aead_decrypt(key,PSA_ALG_GCM,nonce,12,challenge,8,wire,n,wire,sizeof(wire),&len);
}
bool download(){
  File f=SD.open("/cp-ir.tmp",FILE_WRITE);
  if(!f)return false;
  uint8_t req[12]={7};
  uint32_t done=0;
  for(;;){
    size_t n;
    memcpy(req+4,&done,4);
    if(!transfer(req,n)||n<4)return false;
    uint32_t total;
    memcpy(&total,wire,4);
    if(total<8||total>8000000||n<=4||done+n-4>total)return false;
    if(f.write(wire+4,n-4)!=n-4)return false;
    done+=n-4;
    if(done==total)break;
    lcd.fillRect(6,98,228*done/total,6,0x67ff);
  }
  f.close();
  return SD.rename("/cp-ir.tmp","/cp-ir.dat");
}
bool exchange(){
  bool cast=monitor::ready&&monitor::enabled&&mode<=2;
  uint8_t msg[12]={uint8_t(mode),uint8_t(sound|(cast?(cropCYD[mode]?192:128):0))};
  auto &s=kb.keysState();
  msg[2]=s.modifiers;msg[3]=s.fn;
  int i=4;for(auto k:s.hid_keys)if(i<12)msg[i++]=k;
  size_t len=0;
  if(!transfer(msg,len)||len<2)return false;
  uint16_t bytes=wire[0]+256*wire[1];
  if(bytes>2560||bytes+2>len)return false;
  if(sound&&bytes&&speaker.isPlaying(0)<2){
    static int idx=0;idx=(idx+1)%3;
    memcpy(audio[idx],wire+2,bytes);
    speaker.playRaw(audio[idx],bytes/2,16000,false,1,0);
  }
  if(mode==4)banner("TV: WASD + Enter / P / '");
  else if(cast&&len>bytes+2){
    monitor::poll();
    if(monitor::ready)monitor::sendFrame(wire+bytes,len-bytes-2);
    banner(cropCYD[mode]?"CYD 320x240  Crop   OPT > F: Full":"CYD 320x240  Full   OPT > F: Crop");
  }
  else if(len>bytes+2){lcd.drawJpg(wire+bytes+2,len-bytes-2,0,0);notice="";}
  else banner("Waiting for video...");
  return true;
}
void loop(){
  M5Cardputer.update();
  monitor::poll();
  // Local USB shortcut for testing a paired monitor in Game mode only.
  if(Serial.available()&&Serial.read()=='V'&&monitor::ready&&!mode&&!page){
    monitor::enabled=!monitor::enabled;
    Serial.println(monitor::enabled?"CYD on":"CYD off");
  }
  static bool opt=false;
  bool now=kb.keysState().opt||M5Cardputer.BtnA.isPressed();
  if(now&&!opt){pc.stop();cancelIR();menu(page?0:1);}
  opt=now;
  if(page){panel();delay(12);return;}
  if(waitRelease){if(!kb.isPressed()&&!now)waitRelease=false;delay(8);return;}
  if(mode==5&&catalog){remote();delay(10);return;}
  if(!WiFi.isConnected()){
    if(!count&&!savePending){banner("OPT > Wi-Fi to connect");delay(20);return;}
    pc.stop();banner("Wi-Fi connecting...");
    if(millis()-joined>11000){
      savePending=false;if(!count)return;net=(net+1)%count;join(ssid[net],pwd[net]);notice="";
    }
    delay(25);return;
  }
  joined=millis();
  if(savePending&&WiFi.SSID()==pending){
    int i=0;while(i<count&&ssid[i]!=pending)i++;
    if(i==count&&count<5)count++;
    if(i>=5)i=4;
    net=i;ssid[i]=pending;pwd[i]=entry;storeNetworks();entry="";savePending=false;
  }
  if(!pc.connected()){
    banner("PC "+cfg[2]);
    if(millis()-retry<500){delay(10);return;}
    retry=millis();if(!dial()){pc.stop();return;}
  }
  if(mode==5&&!sdOK){banner("IR requires microSD");delay(20);return;}
  if(sdOK&&!catalog&&mode==5){
    banner("Downloading TV remotes...");
    catalog=download();pc.stop();dirty=true;return;
  }
  if(!exchange()){pc.stop();banner("Reconnecting...");}
}

#include <esp32-hal-rmt.h>
int profile=0,total=0;
String query;
bool searching=false,irReady=false;
char title[48];
uint32_t signals[42];
bool loadProfile(int step){
  File f=SD.open("/cp-ir.dat");
  if(!f)return false;
  uint32_t magic=0;
  f.read((uint8_t*)&magic,4);
  f.read((uint8_t*)&total,4);
  if(magic!=0x31525043||total<=0||total>5000)return false;
  int i=profile;
  if(!step)step=1;
  else i+=step;
  for(int tries=0;tries<total;tries++,i+=step){
    i=(i+total)%total;
    if(!f.seek(8+216*i)||f.read((uint8_t*)title,48)!=48)return false;
    title[47]=0;
    String candidate=title;candidate.toLowerCase();
    if(candidate.indexOf(query)<0)continue;
    if(f.read((uint8_t*)signals,sizeof(signals))!=sizeof(signals))return false;
    profile=i;return true;
  }
  return false;
}
void irScreen(){
  lcd.fillScreen(0x0862);
  text(5,4,"IR  "+String(profile+1)+" / "+String(total)+"    [ ] profile",0x67ff);
  text(5,21,String(title).substring(0,38),0xfdaa);
  text(5,38,"WASD move   Enter OK   Q back");
  text(5,51,"H home   I input   M menu   P power");
  text(5,64,"- = vol   U mute   , . channels");
  text(5,77,"J play  K pause  L stop  Z X seek");
  text(5,90,"0-9 digits   B info   G guide");
  text(5,103,"/ find   Tab star   ; favorites");
  text(5,119,searching?"> "+query+"_":"Space match   Fn+1..9 favorites",0x67ff);
}
void irNote(String s){
  lcd.fillRect(0,116,240,19,0x0862);text(5,120,s,0x67ff);
}
bool sendIR(int key){
  static bool toggle=false;
  uint32_t ptr=signals[key];
  if(!ptr)return false;
  File f=SD.open("/cp-ir.dat");
  if(!f||!f.seek(ptr&0x7fffffff))return false;
  uint8_t h[4];
  if(f.read(h,4)!=4)return false;
  if((ptr>>31)&&(toggle=!toggle)){
    if(!f.seek(f.position()+4*h[3])||f.read(h,4)!=4)return false;
  }
  uint16_t hz=h[0]+256*h[1];
  if(hz<30000||hz>60000||!h[3]||h[2]>3)return false;
  static rmt_data_t wave[255];
  if(f.read((uint8_t*)wave,4*h[3])!=4*h[3])return false;
  for(int i=0;i<h[3];i++){wave[i].level0=1;wave[i].level1=0;}
  if(!irReady)irReady=rmtInit(44,RMT_TX_MODE,RMT_MEM_NUM_BLOCKS_1,1000000);
  if(!irReady||!rmtSetCarrier(44,true,false,hz,0.33f))return false;
  for(int i=0;i<h[2];i++){
    if(i)delay(20);
    if(!rmtWrite(44,wave,h[3],500))return false;
  }
  return true;
}
#include "match_ui.h"
void remote(){
  static uint32_t repeat;
  static char last;
  if(dirty){
    dirty=false;last=0;readFav();
    if(!loadProfile(0)){banner("IR: check SD / connect to PC");return;}
    irScreen();
  }
  auto &s=kb.keysState();
  char c=s.enter?'\r':s.del?'\b':s.tab?'\t':s.word.empty()?0:s.word[0];
  if(!c){
    last=0;releaseIR=false;
    if(irState==Probe&&automatic&&int32_t(millis()-due)>=0){++trial;probe();}
    return;
  }
  if(releaseIR)return;
  if(irState==Probe){releaseIR=true;matchingKey(c);return;}
  if(irState==Favorites){
    releaseIR=true;
    if(c=='\b'||c==';'){irState=Normal;irScreen();return;}
    for(int i=0;i<9;i++)if(kb.isKeyPressed(s.shift?"!@#$%^&*("[i]:'1'+i))pickFavorite(i,s.shift);
    return;
  }
  if(c==last&&(!strchr("-=.,wasd[]",c)||searching||millis()-repeat<190))return;
  last=c;repeat=millis();
  if(searching){
    if(c=='\r'){
      query.toLowerCase();
      if(!loadProfile(0)){query="";loadProfile(0);irNote("No match. Type again");return;}
      searching=false;
    }else if(c=='\b'){if(query.length())query.remove(query.length()-1);}
    else if(c>=32&&query.length()<28)query+=c;
    irScreen();return;
  }
  if(s.fn&&c>='1'&&c<='9'){releaseIR=true;pickFavorite(c-'1',false);return;}
  if(c=='\t'){releaseIR=true;addFavorite();return;}
  if(c==';'){releaseIR=true;listFavorites();return;}
  if(irState==Matched){
    if(c=='['||c==']'){matched(c=='['?-1:1);return;}
    if(c=='\r'){irState=Normal;irScreen();irNote(saveCurrent()?"Selected":"SD error");return;}
    if(c=='\b'){irState=Probe;releaseIR=true;++trial;probe();return;}
  }
  if(c==' '){startMatch();return;}
  if(c=='/'){irState=Normal;searching=true;query="";irScreen();return;}
  if(c=='['||c==']'){loadProfile(c=='['?-1:1);irScreen();return;}
  const char *map="pwasd\rqhim=-u.,jklzxebgnvfrtyoc/0123456789";
  auto hit=strchr(map,c);
  if(hit&&hit-map<42)irNote(sendIR(hit-map)?"Sent":"Key missing / try another profile");
}

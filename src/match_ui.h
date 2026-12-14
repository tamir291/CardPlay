IRFavorites fav={};
enum IRState {Normal, Probe, Matched, Favorites};
IRState irState=Normal;
int beforeScan=0,trial=0;
bool automatic=false,delivered=false,releaseIR=false;
uint32_t due=0;
void readFav(){
  fav={};
  if(!SD.exists("/cp-fav.bin"))return;
  File f=SD.open("/cp-fav.bin");
  if(!f||f.read((uint8_t*)&fav,sizeof(fav))!=sizeof(fav))fav={};
  for(auto &id:fav.slots)if(id>5000)id=0;
}
bool writeFav(){
  File f=SD.open("/cp-fav.tmp",FILE_WRITE);
  if(!f||f.write((uint8_t*)&fav,sizeof(fav))!=sizeof(fav))return false;
  f.close();
  if(SD.exists("/cp-fav.bin"))SD.remove("/cp-fav.bin");
  return SD.rename("/cp-fav.tmp","/cp-fav.bin");
}
bool saveCurrent(){
  File f=SD.open("/cp-tv.txt",FILE_WRITE);
  return f&&f.println(profile);
}
void cancelIR(){
  if(irState==Probe)profile=beforeScan;
  irState=Normal;automatic=false;searching=false;releaseIR=true;
}
bool selectIR(int id){
  if(id<0||id>=total)return false;
  int old=profile;query="";profile=id;
  if(loadProfile(0))return true;
  profile=old;return false;
}
void listFavorites(){
  irState=Favorites;
  lcd.fillScreen(0x0862);
  text(5,3,"FAVORITES    1-9 switch   DEL back",0x67ff);
  File f=SD.open("/cp-ir.dat");
  for(int i=0;i<9;i++){
    int id=fav.slots[i]-1;
    char name[48]={};
    if(id>=0&&id<total&&f&&f.seek(8+216*id))f.read((uint8_t*)name,33);
    text(5,17+i*11,String(i+1)+"  "+(name[0]?name:"-"),id==profile?0xfdaa:0xffff);
  }
  text(5,119,"Shift + number: remove",0x67ff);
}
void pickFavorite(int slot,bool remove){
  if(!fav.slots[slot]){irNote("Empty favorite");return;}
  if(remove){
    fav.slots[slot]=0;
    if(!writeFav()){readFav();irNote("SD write error");return;}
    listFavorites();return;
  }
  if(!selectIR(fav.slots[slot]-1)){irNote("Profile not found");return;}
  irState=Normal;irScreen();
  irNote(saveCurrent()?String("Favorite ")+String(slot+1):"SD write error");
}
void addFavorite(){
  int slot=fav.add(profile);
  if(slot<0){listFavorites();irNote("Full: Shift + number removes");return;}
  if(!writeFav()){readFav();irNote("SD write error");return;}
  irState=Normal;irScreen();
  irNote(saveCurrent()?String("Saved!  Fn + ")+String(slot+1):"SD write error");
}
void matchScreen(){
  lcd.fillScreen(0x0862);
  text(5,5,"MATCH   "+String(trial+1)+"/"+String(matcher.used)+"   "+(automatic?"AUTO":"STEP"),0x67ff);
  text(5,23,String(title).substring(0,37),0xfdaa);
  text(5,38,String(matcher.groups[trial].models)+" profiles share this code");
  text(5,56,delivered?"Volume down?":"IR send failed",0xffff,2);
  text(5,83,delivered?"Y  Yes          N  Next":"Enter retry     N  Skip",0x67ff);
  text(5,101,"Space auto/pause    Enter repeat");
  text(5,118,"Del cancel");
}
void probe(){
  if(trial>=int(matcher.used)){
    cancelIR();selectIR(beforeScan);irScreen();irNote("End of list. Space to retry");return;
  }
  auto &g=matcher.groups[trial];
  delivered=selectIR(g.best)&&signals[11]==g.signal&&sendIR(11);
  if(!delivered)automatic=false;
  matchScreen();due=millis()+2600;
}
void startMatch(){
  beforeScan=profile;trial=0;automatic=false;
  irNote("Indexing VOL- ...");
  File f=SD.open("/cp-ir.dat");
  if(!f||!f.seek(8)){irNote("SD read error");return;}
  matcher.used=0;
  IRRow row;
  for(int i=0;i<total;i++){
    if(f.read((uint8_t*)&row,sizeof(row))!=sizeof(row)||!matcher.add(row,i)){
      irNote("Check IR catalog");return;
    }
  }
  f.close();
  if(!matcher.used){irNote("No VOL- codes");return;}
  matcher.rank();irState=Probe;releaseIR=true;probe();
}
void matched(int step){
  if(step){
    File f=SD.open("/cp-ir.dat");
    for(int n=1;n<=total;n++){
      int i=(profile+step*n+total)%total;
      uint32_t code=0;
      if(f&&f.seek(8+216*i+48+44)&&f.read((uint8_t*)&code,4)==4&&code==matcher.groups[trial].signal){
        f.close();selectIR(i);break;
      }
    }
  }
  irScreen();
  text(5,4,"MATCH   [ ] related models          ",0x67ff);
  irNote("Tab star   Enter use   Del next code");
}
void matchingKey(char c){
  if(c=='\b'){cancelIR();selectIR(beforeScan);irScreen();return;}
  if(c=='y'&&delivered){automatic=false;irState=Matched;matched(0);return;}
  if(c=='n'){++trial;probe();return;}
  if(c=='\r'){automatic=false;probe();return;}
  if(c==' '&&delivered){automatic=!automatic;due=millis()+2600;matchScreen();}
}

// Exercise production keyboard/menu logic against a simulated SD and RMT interface.
#include <cstdint>
#include <cassert>
#include <fstream>
#include <vector>
#include <cstring>
#include <set>
#include <map>
#include <string>
#include <iostream>
#include "match.h"
struct String : std::string {
 using std::string::string;
 String(std::string s):std::string(s){}
 String(int i):std::string(std::to_string(i)){}
 void toLowerCase(){for(char &c:*this)c=tolower(c);}
 int indexOf(String s){return int(find(s));}
 String substring(int start,int end){return substr(start,end-start);}
 void remove(int i){erase(i);}
};
std::map<std::string,std::vector<uint8_t>> files;
struct File {
 std::vector<uint8_t>* data;
 size_t pos=0;
 operator bool(){return data;}
 bool seek(size_t n){pos=n;return data&&n<=data->size();}
 size_t position(){return pos;}
 int read(uint8_t*b,size_t n){if(!data||pos+n>data->size())return 0;memcpy(b,data->data()+pos,n);pos+=n;return n;}
 size_t write(uint8_t*b,size_t n){data->assign(b,b+n);return n;}
 int println(int n){return 1;}
 void close(){}
};
const int FILE_WRITE=1;
struct {
 bool exists(std::string k){return files.count(k);}
 void remove(std::string k){files.erase(k);}
 File open(std::string k,int w=0){return File{w||exists(k)?&files[k]:nullptr};}
 bool rename(std::string a,std::string b){files[b]=files[a];remove(a);return true;}
} SD;
struct {void fillScreen(int){} void fillRect(int,int,int,int,int){} } lcd;
void text(int,int,String,int=0,int=1){}
void banner(String){}
void delay(int){}
uint32_t clockMs=10;
uint32_t millis(){return clockMs;}
bool dirty=true;
IRIndex matcher;
struct Keys {bool enter=false,del=false,tab=false,fn=false,shift=false;std::string word;};
struct {
 Keys key;
 Keys& keysState(){return key;}
 bool isKeyPressed(char c){return key.word.find(c)!=std::string::npos;}
} kb;
#include "remote.h"
void hit(char c,bool fn=false,bool shift=false){
 kb.key={c=='\r',c=='\b',c=='\t',fn,shift,std::string(1,c)};
 remote();remote();kb.key={};remote();
}
int main(){
 std::ifstream f("ir/catalog.dat",std::ios::binary);
 files["/cp-ir.dat"]={std::istreambuf_iterator<char>(f),{}};
 remote();
 assert(total==1123);
 hit(' ');assert(irState==Probe&&matcher.used==376&&sent==1);
 std::set<unsigned> seen;
 int covered=0;
 while(irState==Probe){
   auto &g=matcher.groups[trial];
   assert(delivered&&signals[11]==g.signal&&seen.insert(g.signal).second);
   covered+=g.models;
   hit('n');
 }
 assert(seen.size()==376&&covered==858&&profile==0);
 hit(' ');hit(' ');assert(automatic);
 clockMs+=2700;remote();assert(trial==1);
 hit('y');assert(irState==Matched&&!automatic);
 int initial=profile;
 hit(']');assert(profile!=initial&&signals[11]==matcher.groups[1].signal);
 int first=profile;
 hit('\t');assert(fav.find(first)==0&&irState==Normal);
 hit(']');int second=profile;hit('\t');assert(fav.find(second)==1);
 fav={};readFav();assert(fav.find(first)==0);
 hit('1',true);assert(profile==first);
 hit(';');hit('2');assert(profile==second);
 hit(';');hit('!',false,true);assert(fav.find(first)==-1&&fav.find(second)==1);
 hit('\b');hit(' ');hit('n');hit('\b');assert(profile==second);
 hit(' ');hit('y');hit('\b');assert(irState==Probe&&trial==1);
 cancelIR();assert(profile==second&&!automatic);
 std::cout<<"OK: 376 codes, 858 profiles, Y/N, auto, cancel, variants, saved slots, delete and switch\n";
}

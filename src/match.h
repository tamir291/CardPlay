#pragma once
#include <stdint.h>
struct IRRow {
  char name[48];
  uint32_t codes[42];
};
static_assert(sizeof(IRRow)==216,"IR catalog format");
struct IRGroup {
  uint32_t signal;
  uint16_t best,models;
  uint8_t score;
};
struct IRIndex {
  IRGroup groups[1400];
  unsigned used;
  bool add(const IRRow &row,int id){
    uint32_t signal=row.codes[11];
    if(!signal)return true;
    unsigned i=0;
    while(i<used&&groups[i].signal!=signal)i++;
    if(i==used){
      if(used>=1400)return false;
      groups[used++]={signal,0,0,0};
    }
    auto &g=groups[i];
    ++g.models;
    int score=0;
    for(auto p:row.codes)score+=p!=0;
    if(score>g.score){g.score=score;g.best=id;}
    return true;
  }
  void rank(){
    for(unsigned i=1;i<used;i++){
      IRGroup g=groups[i];unsigned j=i;
      while(j&&groups[j-1].models<g.models){groups[j]=groups[j-1];--j;}
      groups[j]=g;
    }
  }
};
struct IRFavorites {
  uint16_t slots[9]; // one-based profile number, zero is empty
  int find(int id)const{
    for(int i=0;i<9;i++)if(slots[i]==id+1)return i;
    return -1;
  }
  int add(int id){
    int i=find(id);
    if(i<0){i=find(-1);if(i>=0)slots[i]=id+1;}
    return i;
  }
};

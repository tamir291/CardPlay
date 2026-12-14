#pragma once
struct rmt_data_t { unsigned duration0:15,level0:1,duration1:15,level1:1; };
enum {RMT_TX_MODE,RMT_MEM_NUM_BLOCKS_1};
int sent=0;
bool rmtInit(int,int,int,int){return true;}
bool rmtSetCarrier(int,bool,bool,int,float){return true;}
bool rmtWrite(int,rmt_data_t*,int,int){sent++;return true;}

#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <new>

class Terminal {
public:
    static constexpr int cols=40, rows=13, historyRows=192;
    struct Cell { char glyph=' '; uint8_t color=7; };
    using Line=Cell[cols];
    bool dirty=true, cursorVisible=true, applicationArrows=false;
    int x=0,y=0,offset=0;
    void reset(){new(this) Terminal();}
    const Cell *line(int row) const {
        int index=row-offset;
        if(index>=0) return active()[index];
        return history[(head+historyRows+index)%historyRows];
    }
    void review(int delta) {
        offset=std::max(0,std::min(alternate?0:used,offset+delta)); dirty=true;
    }
    void feed(uint8_t c) {
        if (c==27) {
            if(state==StringData) state=StringEscape;
            else state=Escape;
            return;
        }
        switch(state) {
        case StringEscape: state=c=='\\'?Text:StringData; return;
        case StringData: if(c==7)state=Text; return;
        case Charset: state=Text; return;
        case Escape:
            state=Text;
            if(c=='['){state=CSI; std::fill_n(params,12,0); count=1; privateMode=false;}
            else if(c==']'||c=='P'||c=='_'||c=='^'||c=='X')state=StringData;
            else if(c=='('||c==')')state=Charset;
            else if(c=='7')save();
            else if(c=='8')restore();
            else if(c=='D')index();
            else if(c=='E'){x=0;index();}
            else if(c=='M'){if(y==top)scroll(false,top,bottom,1);else y=std::max(0,y-1);dirty=true;}
            else if(c=='c')reset();
            return;
        case CSI:
            if(c=='?')privateMode=true;
            else if(c>='0'&&c<='9')params[count-1]=std::min(9999,params[count-1]*10+c-'0');
            else if(c==';'||c==':')count=std::min(count+1,12);
            else if(c>=0x40&&c<=0x7e){state=Text;command(c);}
            return;
        case Text: break;
        }
        if(c=='\r'){x=0; pendingWrap=false;}
        else if(c=='\n'||c==11||c==12){pendingWrap=false;index();}
        else if(c=='\b'){x=std::max(0,x-1);pendingWrap=false;}
        else if(c=='\t'){x=std::min(cols-1,(x/8+1)*8);pendingWrap=false;}
        else if(c>=32&&c!=127) {
            if((c&0xc0)==0x80)return;
            if(pendingWrap){x=0;index();}
            auto &cell=active()[y][x];
            cell.glyph=c<128?char(c):'?';
            cell.color=color;
            pendingWrap=x==cols-1;
            if(!pendingWrap)++x;
        }
        dirty=true;
    }
private:
    enum State {Text,Escape,CSI,StringData,StringEscape,Charset} state=Text;
    Line primary[rows]{}, secondary[rows]{}, history[historyRows]{};
    int head=0,used=0,top=0,bottom=rows-1,savedX=0,savedY=0,primaryX=0,primaryY=0;
    int params[12]{},count=0;
    uint8_t color=7;
    bool alternate=false,privateMode=false,pendingWrap=false;
    Line *active(){return alternate?secondary:primary;}
    const Line *active()const{return alternate?secondary:primary;}
    void save(){savedX=x;savedY=y;}
    void restore(){x=savedX;y=savedY;pendingWrap=false;dirty=true;}
    void blank(int row,int start=0,int end=cols){std::fill(active()[row]+start,active()[row]+end,Cell{});}
    void scroll(bool up,int first,int last,int amount) {
        amount=std::min(amount,last-first+1);
        auto *lines=active();
        if(up) {
            if(!alternate&&first==0&&last==rows-1) {
                for(int i=0;i<amount;++i) {
                    std::memcpy(history[head],lines[i],sizeof(Line));
                    head=(head+1)%historyRows;used=std::min(historyRows,used+1);
                }
                if(offset)offset=std::min(used,offset+amount);
            }
            std::memmove(lines+first,lines+first+amount,(last-first+1-amount)*sizeof(Line));
            for(int i=last-amount+1;i<=last;++i)blank(i);
        }else{
            std::memmove(lines+first+amount,lines+first,(last-first+1-amount)*sizeof(Line));
            for(int i=first;i<first+amount;++i)blank(i);
        }
        dirty=true;
    }
    void index(){if(y==bottom)scroll(true,top,bottom,1);else y=std::min(rows-1,y+1);}
    void mode(int p,bool on) {
        if(p==1)applicationArrows=on;
        if(p==25)cursorVisible=on;
        if((p==47||p==1047||p==1049)&&alternate!=on) {
            if(on){primaryX=x;primaryY=y;x=0;y=0;}
            alternate=on; offset=0; top=0; bottom=rows-1;
            if(on){for(int i=0;i<rows;++i)blank(i);}
            else{x=primaryX;y=primaryY;}
        }
    }
    void command(uint8_t c) {
        int n=std::max(1,params[0]), p=params[0], k=std::min(n,cols-x);
        if(c!='m')pendingWrap=false;
        dirty=true;
        if(privateMode){if(c=='h'||c=='l')for(int i=0;i<count;++i)mode(params[i],c=='h');return;}
        auto *row=active()[y];
        switch(c) {
        case 'A': y=std::max(0,y-n);break;
        case 'B': y=std::min(rows-1,y+n);break;
        case 'C': x=std::min(cols-1,x+n);break;
        case 'D': x=std::max(0,x-n);break;
        case 'E': y=std::min(rows-1,y+n);x=0;break;
        case 'F': y=std::max(0,y-n);x=0;break;
        case 'G': case '`': x=std::min(cols,n)-1;break;
        case 'd': y=std::min(rows,n)-1;break;
        case 'H': case 'f': y=std::min(rows,n)-1;x=std::min(cols,std::max(1,params[1]))-1;break;
        case 'J':
            if(p==3){used=0;offset=0;break;}
            if(p==0){blank(y,x);for(int i=y+1;i<rows;++i)blank(i);}
            else if(p==1){for(int i=0;i<y;++i)blank(i);blank(y,0,x+1);}
            else if(p==2){for(int i=0;i<rows;++i)blank(i);}
            break;
        case 'K': if(p==0)blank(y,x);else if(p==1)blank(y,0,x+1);else if(p==2)blank(y);break;
        case 'X': blank(y,x,x+k);break;
        case '@': std::memmove(row+x+k,row+x,(cols-x-k)*sizeof(Cell));blank(y,x,x+k);break;
        case 'P': std::memmove(row+x,row+x+k,(cols-x-k)*sizeof(Cell));blank(y,cols-k);break;
        case 'L': case 'M': if(y>=top&&y<=bottom)scroll(c=='M',y,bottom,n);break;
        case 'S': case 'T': scroll(c=='S',top,bottom,n);break;
        case 'r': {
            int last=params[1]?std::min(rows,params[1]):rows;
            if(n<last){top=n-1;bottom=last-1;x=y=0;}
            break;
        }
        case 's':save();break;
        case 'u':restore();break;
        case 'm':
            for(int i=0;i<count;++i) {
                int v=params[i];
                if(v==38||v==48){if(i+1<count)i+=params[i+1]==2?4:params[i+1]==5?2:1;}
                else if(v==0||v==39)color=7;
                else if(v>=30&&v<=37)color=v-30;
                else if(v>=90&&v<=97)color=v-90+8;
            }
            break;
        }
    }
};

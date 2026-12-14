"""Pack CC0 Flipper-IRDB entertainment remote profiles as 1 MHz RMT timings."""
import re,zipfile,struct,collections
from pathlib import Path
z=zipfile.ZipFile('db.zip')
Path('LICENSE-IRDB.txt').write_bytes(z.read('Flipper-IRDB-main/LICENSE'))
categories=dict(zip('TVs Projectors Monitors Audio_and_Video_Receivers Streaming_Devices SoundBars Speakers Cable_Boxes DVB-T TV_Tuner Multimedia Computers DVD_Players Blu-Ray CD_Players Converters Consoles VCR Videoconferencing'.split(),'TV PJ MON AVR BOX BAR SPK BOX DVB TUN MEDIA PC DVD BD CD AV GAME VCR VC'.split()))
aliases=['power onoff poweron pwr standby poweroff','up arrowup navup','left arrowleft navleft','down arrowdown navdown','right arrowright navright','ok enter select center confirm','back return prevmenu exit','home smart smarttv menu','input source inputsource av tvav inputs','menu settings setup options','vol+ volup volumeup volume+ volplus v+ louder','vol- voldn voldown volumedown volume- volminus v- quieter','mute volmute silent','ch+ chnext chup channelup progup p+','ch- chprev chdn chdown channeldown progdn p-','play playpause resume','pause playpause','stop','rewind rwd fastba rew backward','fastforward forward fastfo fwd ff','exit cancel','info display','guide epg','next skipnext','prev previous skipprev','red','green','yellow','blue','subtitle sub','netflix','audio sound']+[str(i)+' num'+str(i)+' digit'+str(i) for i in range(10)]
assert len(aliases)==42

def wave(d,tog=0):
    p=d.get('protocol','raw')
    if p=='raw':
        f=int(d['frequency'])
        q=list(map(int,d['data'].split()))
        if not 30000<=f<=60000 or not 4<=len(q)<=500:return
        return f,1,q
    a,c=(int.from_bytes(bytes.fromhex(d[k]),'little') for k in ('address','command'))
    if p.startswith('SIRC'):
        v=(a<<7)|c
        return 40000,3,[2400,600]+[x for i in range(int(p[4:] or 12)) for x in (1200 if (v>>i)&1 else 600,600)]
    if p in ('RC5','RC5X','RC6'):
        six=p=='RC6'
        bits=('1000'+str(tog)+f'{a:08b}{c:08b}') if six else ('1'+str(int(p=='RC5'))+str(tog)+f'{a:05b}{c&63:06b}')
        q=[2666,889] if six else []
        for i,b in enumerate(bits):
            for value in (int(b),1-int(b)):
                dur=(888 if i==4 else 444) if six else 889
                mark=value==int(six)
                if not q and not mark:continue
                if mark==(len(q)%2==0):q.append(dur)
                else:q[-1]+=dur
        return 36000,1,q
    f,n,head,u,zr,one=38000,32,[9000,4500],560,560,1690
    if p=='NECext':v=a|(c<<16)
    elif p=='NEC42':v=a|((~a&8191)<<13)|(c<<26)|((~c&255)<<34);n=42
    elif p=='RCA':
        v=(a&15)|(c<<4)|((~a&15)<<12)|((~c&255)<<16)
        f,n,head,u,zr,one=56000,24,[4000,4000],500,1000,2000
    elif p=='Kaseikyo':
        f,n,head,u,zr,one=37000,48,[3456,1728],432,432,1296
        v=a>>8&65535
        x=(v>>8)^(v&255)
        b=(a&240)|((x^(x>>4))&15)
        m=(a&15)|((c&15)<<4)
        l=((a>>24&3)<<6)|(c>>4)
        v|=b<<16|m<<24|l<<32|(b^m^l)<<40
    elif p in ('NEC','Samsung32','Pioneer'):
        if p=='Samsung32':head=[4500,4500]
        if p=='Pioneer':f,head,u,zr,one=40000,[8500,4250],530,530,1590
        v=a|((a if p=='Samsung32' else ~a&255)<<8)|(c<<16)|((~c&255)<<24)
    else:return
    return f,1,head+[x for i in range(n) for x in (u,one if (v>>i)&1 else zr)]+[u]

def pack(w):
    f,r,q=w
    if len(q)%2:q=q+[3000]
    return struct.pack('<HBB',f,r,len(q)//2)+struct.pack('<'+'H'*len(q),*[max(1,min(32767,n)) for n in q])

rows=[];counts=collections.Counter()
for path in z.namelist():
    parts=path.split('/')
    if not path.lower().endswith('.ir') or parts[1] not in categories:continue
    codes={}
    for section in re.split(r'(?m)^name:\s*',z.read(path).decode('utf8','ignore'))[1:]:
        name=re.sub('[^a-z0-9+-]','',section.splitlines()[0].lower())
        d=dict(re.findall(r'(?m)^(\w+):[ \t]*(.*)$',section.replace('\r','')))
        try:
            w=wave(d)
            if w:
                second=pack(wave(d,1)) if d.get('protocol','').startswith('RC') and d['protocol']!='RCA' else b''
                codes.setdefault(name,(pack(w),second))
        except (ValueError,KeyError,IndexError):continue
    fields=[next((codes[k] for k in names.split() if k in codes),None) for names in aliases]
    if not any(fields):continue
    tag=categories[parts[1]]
    title=Path(path).stem.replace('_',' ')
    if len(parts)>3 and parts[-2].lower() not in title.lower():title=parts[-2]+' '+title
    name=tag+' '+title
    rows.append((name,fields))
    counts[tag]+=1
rows.sort(key=lambda t:(not t[0].startswith('TV '),t[0].lower()))
header=struct.pack('<4sI',b'CPR1',len(rows))
offset=len(header)+len(rows)*(48+42*4)
payload=bytearray()
index=bytearray(header)
cache={}
with open('profiles.txt','w') as listing:
    for name,fields in rows:
        index+=struct.pack('48s',name.encode('ascii','ignore')[:47])
        print(name,sum(bool(x) for x in fields),file=listing)
        for field in fields:
            if field and field not in cache:
                base=offset+len(payload)
                first,second=field
                cache[field]=base|(0x80000000 if second else 0)
                payload+=first+second
            index+=struct.pack('<I',cache.get(field,0))
assert len(index)==offset
Path('catalog.dat').write_bytes(index+payload)
print(len(rows),counts,len(cache),len(index+payload))

"""CardPlay 6. Encrypted handheld transport, independent browser view."""
import os,sys,signal,time,struct,threading,subprocess,secrets,socket,io
from pathlib import Path
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.exceptions import InvalidTag
from PIL import Image,ImageDraw,ImageFilter,ImageOps,ImageFont
from evdev import UInput,ecodes as E
import host as h
from viewer import Viewer
from isolated import supervise
from terminal import Terminal

root=Path(__file__).resolve().parent
key=bytes(map(int,(root/'src/pair.h').read_text().split('{')[1].split('}')[0].split(',')))
cipher=AESGCM(key)
game=[None,None,None]
desktop=[None,None,None]
stop=threading.Event()
desktop_wanted=threading.Event()
allow_desktop_tv='--share-desktop' in sys.argv
desk_active=False
session=threading.Lock()
modes=['Game','Desktop','Steam','SSH','TV','IR','PC media']
catalog=(root/'ir/catalog.dat').read_bytes()
media={26:E.KEY_UP,4:E.KEY_LEFT,22:E.KEY_DOWN,7:E.KEY_RIGHT,40:E.KEY_ENTER,
       20:E.KEY_ESC,44:E.KEY_PLAYPAUSE,13:E.KEY_PREVIOUSSONG,14:E.KEY_NEXTSONG,
       16:E.KEY_MUTE,45:E.KEY_VOLUMEDOWN,46:E.KEY_VOLUMEUP,9:E.KEY_F,
       51:E.KEY_UP,54:E.KEY_LEFT,55:E.KEY_DOWN,56:E.KEY_RIGHT,42:E.KEY_BACKSPACE}
HID={i+4:getattr(E,'KEY_'+c) for i,c in enumerate('ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890')}
HID.update(dict(enumerate([E.KEY_ENTER,E.KEY_ESC,E.KEY_BACKSPACE,E.KEY_TAB,E.KEY_SPACE,E.KEY_MINUS,E.KEY_EQUAL,E.KEY_LEFTBRACE,E.KEY_RIGHTBRACE,E.KEY_BACKSLASH,E.KEY_BACKSLASH,E.KEY_SEMICOLON,E.KEY_APOSTROPHE,E.KEY_GRAVE,E.KEY_COMMA,E.KEY_DOT,E.KEY_SLASH],40)))
HID.update({79:E.KEY_RIGHT,80:E.KEY_LEFT,81:E.KEY_DOWN,82:E.KEY_UP})
HID.update({58+i:getattr(E,'KEY_F'+str(i+1)) for i in range(12)})
pad={26:E.KEY_UP,4:E.KEY_LEFT,22:E.KEY_DOWN,7:E.KEY_RIGHT,13:E.KEY_Z,14:E.KEY_X,15:E.KEY_LEFTSHIFT,40:E.KEY_ENTER,20:E.KEY_ESC,44:E.KEY_SPACE}
# Either thumb can handle movement on the printed cursor cluster.
pad.update({51:E.KEY_UP,54:E.KEY_LEFT,55:E.KEY_DOWN,56:E.KEY_RIGHT,
            29:E.KEY_Z,27:E.KEY_X,6:E.KEY_LEFTSHIFT,44:E.KEY_Z,40:E.KEY_Z,
            52:E.KEY_X,19:E.KEY_LEFTSHIFT,42:E.KEY_ESC,43:E.KEY_SPACE})
arrows={51:82,54:80,55:81,56:79,53:41}
mods=[E.KEY_LEFTCTRL,E.KEY_LEFTSHIFT,E.KEY_LEFTALT]
def translate(mode,codes,mod,fn):
    dx=dy=0
    if mode==6:return {media[c] for c in codes if c in media},0,0
    if mode in (0,4):
        keys={pad[c] for c in codes if c in pad}
        if mod&2:keys.add(E.KEY_LEFTSHIFT)
        if fn and 40 in codes:keys.discard(E.KEY_Z);keys.add(E.KEY_ENTER)
        if fn and 44 in codes:keys.discard(E.KEY_Z);keys.add(E.KEY_SPACE)
        return keys,0,0
    pressed={k for i,k in enumerate(mods) if mod&(1<<i)}
    for c in codes:
        if fn and c in (26,4,22,7,13,14):
            step=3 if mod&2 else 13
            if c==26:dy=-step
            if c==22:dy=step
            if c==4:dx=-step
            if c==7:dx=step
            if c==13:pressed.add(E.BTN_LEFT)
            if c==14:pressed.add(E.BTN_RIGHT)
        else:
            if fn:c=arrows.get(c,c+28 if 30<=c<=39 else c)
            if mode==2:c={26:82,4:80,22:81,7:79,13:40,14:41,51:82,54:80,55:81,56:79,29:40,27:41,42:41}.get(c,c)
            if c in HID:pressed.add(HID[c])
    return pressed,dx,dy

class Inputs:
    def __init__(self):
        self.held=set()
        self.kbd=UInput({E.EV_KEY:sorted(set(HID.values())|set(mods)|set(media.values()))},name='CardPlay Keys')
        self.mouse=UInput({E.EV_KEY:[E.BTN_LEFT,E.BTN_RIGHT],E.EV_REL:[E.REL_X,E.REL_Y]},name='CardPlay Mouse')
    def send(self,pressed,dx=0,dy=0):
        for state,events in [(0,self.held-pressed),(1,pressed-self.held)]:
            for k in sorted(events,key=lambda k:(k not in mods) if state else (k in mods)):
                dev=self.mouse if k in (E.BTN_LEFT,E.BTN_RIGHT) else self.kbd
                dev.write(E.EV_KEY,k,state)
        self.held=pressed
        if dx:self.mouse.write(E.EV_REL,E.REL_X,dx)
        if dy:self.mouse.write(E.EV_REL,E.REL_Y,dy)
        self.kbd.syn();self.mouse.syn()
    def close(self):
        self.send(set());self.kbd.close();self.mouse.close()

class Audio:
    def __init__(self):
        self.buf=bytearray()
        self.lock=threading.Lock()
        sink=subprocess.check_output(['pactl','get-default-sink'],text=True).strip()
        self.proc=subprocess.Popen(['parec','-d',sink+'.monitor','--raw','--format=s16le','--rate=16000','--channels=1','--latency-msec=15'],stdout=subprocess.PIPE)
        threading.Thread(target=self.pump,daemon=True).start()
    def pump(self):
        while b:=self.proc.stdout.read(320):
            with self.lock:
                self.buf.extend(b)
                del self.buf[:-2560]
    def take(self):
        with self.lock:
            data=bytes(self.buf);self.buf.clear();return data
    def close(self):
        self.proc.terminate();self.proc.wait(timeout=2)

def message(text):
    im=Image.new('RGB',(240,134),'#081925')
    d=ImageDraw.Draw(im)
    d.text((10,14),'CARDPLAY   /   06',fill='#5eead4')
    d.text((10,48),text,fill='white')
    d.text((10,112),'OPT   Quick settings',fill='#71c8ff')
    buf=io.BytesIO();im.save(buf,'JPEG',quality=78)
    return buf.getvalue()

def display_jpeg(source, crop=True, *, raw=False):
    """Produce baseline JPEG for the native LCD within the ADV audio budget."""
    if raw:
        frame=Image.frombytes('RGBA',(len(source)//960,240),source).convert('RGB')
    else:
        with Image.open(io.BytesIO(source)) as im:
            frame=im.convert('RGB')
    if crop and frame.width>=320 and frame.height==240:
        left=(frame.width-320)//2
        frame=frame.crop((left,0,left+320,240))
    elif crop:
        frame=ImageOps.fit(frame,(320,240),method=Image.Resampling.LANCZOS)
    else:
        frame=frame.resize((320,240),Image.Resampling.LANCZOS)
    frame=frame.filter(ImageFilter.UnsharpMask(radius=0.85,percent=85,threshold=4))
    for quality in (92,87,81,74,65,56,46,36,26,16,8):
        buf=io.BytesIO()
        frame.save(buf,'JPEG',quality=quality,subsampling=2)
        if buf.tell()<=19382-2560:
            return buf.getvalue()
    return b''

def display_message(desktop):
    # Draw text directly at panel resolution, without scaling the ADV banner.
    im=Image.new('RGB',(320,240),'#081925')
    d=ImageDraw.Draw(im)
    try:
        regular=ImageFont.truetype("NotoSans-Regular.ttf",15)
        heading=ImageFont.truetype("NotoSans-Regular.ttf",22)
    except OSError:
        regular=heading=ImageFont.load_default()
    d.text((16,16),'CARDPLAY    /    CYD',font=regular,fill='#5eead4')
    d.line((16,52,303,52),fill='#237777')
    d.text((16,83),'Select a screen on PC' if desktop else 'Start Rain World',font=heading,fill='white')
    d.text((16,128),'KDE screen sharing' if desktop else 'Or choose Desktop in OPT',font=regular,fill='#b9ccdb')
    d.text((16,199),'OPT + F   Crop / Full',font=regular,fill='#71c8ff')
    buf=io.BytesIO()
    im.save(buf,'JPEG',quality=92,subsampling=2)
    return buf.getvalue()

display_idle=(display_message(False),display_message(True))

def desktop_worker():
    global desk_active
    while not stop.is_set():
        if not desktop_wanted.wait(.5):continue
        desktop_wanted.clear()
        if desk_active:continue
        try:
            source,bus=h.capture()
        except (SystemExit,Exception) as e:
            print('KDE capture:',e,flush=True)
            continue
        p=h.pipeline(source,desktop)
        p.set_state(h.Gst.State.PLAYING)
        desk_active=True
        watch=p.get_bus()
        while not stop.is_set():
            msg=watch.timed_pop_filtered(h.Gst.SECOND,h.Gst.MessageType.ERROR|h.Gst.MessageType.EOS)
            if msg:break
        desk_active=False
        desktop[:]=[None,None,None]
        p.set_state(h.Gst.State.NULL)

def rain_worker():
    while not stop.is_set():
        source=h.game_source()
        if source:
            xid=int(source.split('xid=')[1].split()[0])
            h.focused=False
            focus_stop=threading.Event()
            threading.Thread(target=h.guard_focus,args=(xid,focus_stop),daemon=True).start()
            supervise(source,h.lock,game,stop)
            focus_stop.set()
            h.focused=False
            game[:]=[None,None,None]
        stop.wait(1)

class Card(h.socketserver.StreamRequestHandler):
    def handle(self):
        self.connection.settimeout(2)
        self.connection.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
        audio=term=None
        owner=False
        previous=-1
        seq=frames=presses=0
        since=time.monotonic()
        try:
            challenge=self.rfile.read(8)
            if len(challenge)!=8:return
            salt=secrets.token_bytes(8)
            self.wfile.write(salt)
            while not stop.is_set():
                request=self.rfile.read(28)
                if len(request)!=28:break
                data=cipher.decrypt(salt+struct.pack('<I',seq),request,challenge)
                seq+=1
                if not owner:
                    owner=session.acquire(False)
                    if not owner:return
                mode,sound,mod,fn=data[:4]
                external=bool(sound&0x80) and mode in (0,1,2)
                crop=bool(sound&0x40)
                sound &= 1
                if mode==7:
                    offset=struct.unpack_from('<I',data,4)[0]
                    if offset>=len(catalog):break
                    block=catalog[offset:offset+12288]
                    packet=cipher.encrypt(salt+struct.pack('<I',seq),struct.pack('<I',len(catalog))+block,challenge)
                    seq+=1
                    self.wfile.write(struct.pack('<H',len(packet))+packet)
                    if offset+len(block)==len(catalog):print('IR catalog sent',flush=True)
                    continue
                if mode>=len(modes) or mode==5:break
                codes=[c for c in data[4:] if c]
                if mode!=previous:
                    print('CardPlay v6 ·',modes[mode],flush=True)
                    if mode in (1,2) and not desk_active:desktop_wanted.set()
                    if mode==2:subprocess.Popen(['steam','steam://open/bigpicture'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
                    if mode in (0,4) and not h.focused:
                        src=h.game_source()
                        if src:subprocess.run(['wmctrl','-ia',hex(int(src.split('xid=')[1].split()[0]))])
                    if term:term.close();term=None
                    if mode==3:term=Terminal()
                    previous=mode
                if sound and audio is None:audio=Audio()
                if not sound and audio:audio.close();audio=None
                pressed,dx,dy=translate(mode,codes,mod,fn)
                if mode==3 or (mode in (0,4) and not h.focused) or (mode in (1,2) and not desktop[0]):
                    pressed=set();dx=dy=0
                presses+=len(pressed-inputs.held)
                inputs.send(pressed,dx,dy)
                if mode==3:
                    jpg=term.read([arrows.get(k,k) if fn else k for k in codes],mod)
                    time.sleep(.025)
                elif mode==6:
                    jpg=media_help
                    time.sleep(.025)
                elif mode==4:
                    jpg=b''
                    time.sleep(.012)
                else:
                    source=desktop if mode in (1,2) else game
                    with h.lock:
                        slot=2 if external and len(source)>2 and source[2] else 0
                        if source[slot] is getattr(self,'last',None):
                            h.lock.wait_for(lambda:source[slot] is not getattr(self,'last',None),.034)
                        self.last=source[slot]
                        big=source[1]
                    if not external:
                        jpg=self.last or (portal_wait if mode in (1,2) else no_game)
                    elif not self.last:
                        jpg=display_idle[mode in (1,2)]
                    else:
                        full=self.last if slot==2 else (big or self.last)
                        if full is not getattr(self,'last_full',None) or self.last_crop!=crop:
                            self.scaled=display_jpeg(full,crop,raw=slot==2)
                            self.last_full=full
                            self.last_crop=crop
                        jpg=self.scaled
                pcm=audio.take() if audio else b''
                if len(jpg)+len(pcm)>19382:pcm=b''
                if len(jpg)>19382:
                    buf=io.BytesIO()
                    Image.open(io.BytesIO(jpg)).save(buf,'JPEG',quality=50)
                    jpg=buf.getvalue()
                payload=struct.pack('<H',len(pcm))+pcm+jpg
                packet=cipher.encrypt(salt+struct.pack('<I',seq),payload,challenge)
                seq+=1
                self.wfile.write(struct.pack('<H',len(packet))+packet)
                frames+=1
                now=time.monotonic()
                if now-since>5:
                    print(modes[mode],round(frames/(now-since),1),'Hz',presses,'presses','audio',bool(audio),'CYD',external,flush=True)
                    since=now;frames=presses=0
        except (OSError,InvalidTag):pass
        finally:
            if owner:
                inputs.send(set())
                session.release()
            if audio:audio.close()
            if term:term.close()

def main():
    global inputs,portal_wait,no_game,media_help
    media_help=message("PC MEDIA   /   Space: play/pause\nJ/K: prev/next    F: fullscreen\n-/=: volume   M: mute\nWASD: move   Enter: OK  Q: back")
    portal_wait=message('Select monitor on PC\nKDE screen sharing')
    no_game=message('Start Rain World or\nchoose Desktop in OPT')
    ip=(root/'SD/cardplay.txt').read_text().splitlines()[2]
    h.pin=secrets.token_hex(5)
    h.frames=desktop if allow_desktop_tv else game
    h.focused=False
    inputs=Inputs()
    with h.Server((ip,9382),Card) as server,h.ThreadingHTTPServer((ip,9380),Viewer) as tv:
        for target in [server.serve_forever,tv.serve_forever,rain_worker]:
            threading.Thread(target=target,daemon=True).start()
        print(f'CardPlay · http://{ip}:9380/{h.pin} · TV: '+('Desktop' if allow_desktop_tv else 'Rain World'),flush=True)
        if allow_desktop_tv:desktop_wanted.set()
        try:desktop_worker()
        except KeyboardInterrupt:pass
        finally:stop.set();inputs.close()

if __name__=='__main__':main()

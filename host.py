import os, socket, socketserver, threading, secrets, time, sys, signal
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import gi
gi.require_version('Gst','1.0')
from gi.repository import Gst, GLib, GLibUnix
from evdev import UInput, ecodes as E

Gst.init(None)
lock = threading.Condition()
frames = [None,None]
controller = threading.Lock()
focused=True

def guard_focus(xid,stop=None):
    import subprocess
    global focused
    while stop is None or not stop.is_set():
        try:
            active=subprocess.check_output(['xprop','-root','_NET_ACTIVE_WINDOW'],timeout=.5)
            focused=int(active.split()[-1],16)==xid
        except (ValueError,IndexError,OSError,subprocess.SubprocessError):
            focused=False
        time.sleep(.15)

keys = [E.KEY_UP,E.KEY_LEFT,E.KEY_DOWN,E.KEY_RIGHT,E.KEY_Z,E.KEY_X,E.KEY_LEFTSHIFT,E.KEY_ENTER,E.KEY_ESC,E.KEY_SPACE]

def game_source():
    import re,subprocess
    windows=subprocess.check_output(['xwininfo','-root','-tree'],text=True,errors='replace')
    match=re.search(r'(0x[0-9a-f]+) "Rain World": \("steam_app_312520"',windows)
    if match:
        return f'ximagesrc xid={int(match[1],16)} use-damage=false show-pointer=false ! video/x-raw,framerate=30/1'
    return None

def capture():
    import dbus
    from dbus.mainloop.glib import DBusGMainLoop
    DBusGMainLoop(set_as_default=True)
    bus=dbus.SessionBus()
    dest='org.freedesktop.portal.Desktop'
    obj=bus.get_object(dest,'/org/freedesktop/portal/desktop')
    portal=dbus.Interface(obj,'org.freedesktop.portal.ScreenCast')
    def request(method,*args,**opts):
        token='cp'+secrets.token_hex(8)
        path='/org/freedesktop/portal/desktop/request/'+bus.get_unique_name()[1:].replace('.','_')+'/'+token
        loop=GLib.MainLoop()
        result=[]
        def done(code,data):
            result.extend([code,data])
            loop.quit()
        match=bus.add_signal_receiver(done,'Response','org.freedesktop.portal.Request',path=path)
        method(*args,dict(opts,handle_token=token))
        loop.run()
        match.remove()
        if result[0]: sys.exit('Захват отменён')
        return result[1]
    session=dbus.ObjectPath(request(portal.CreateSession,session_handle_token='cp'+secrets.token_hex(8))['session_handle'])
    request(portal.SelectSources,session,types=dbus.UInt32(3),multiple=False)
    node=request(portal.Start,session,'')['streams'][0][0]
    fd=portal.OpenPipeWireRemote(session,{}).take()
    return f'pipewiresrc fd={fd} path={node} do-timestamp=true',bus

def pipeline(source,target=None):
    if target is None: target=frames
    desc=source+' ! videorate max-rate=30 drop-only=true ! tee name=t '
    for i,(w,h,q) in enumerate([(240,134,65),(960,540,76)]):
        desc+=f't. ! queue leaky=downstream max-size-buffers=1 ! videoscale ! videoconvert ! video/x-raw,format=I420,width={w},height={h},pixel-aspect-ratio=1/1 ! jpegenc quality={q} ! appsink name=s{i} emit-signals=true sync=false max-buffers=1 drop=true '
    if len(target)>2:
        # Keep the CYD path uncompressed until final framing. RGBA rows have
        # no alignment padding, so the receiver can infer width from length.
        desc+=('t. ! queue leaky=downstream max-size-buffers=1 ! '
               'videoscale method=lanczos add-borders=false ! videoconvert ! '
               'video/x-raw,format=RGBA,height=240,width=(int)[32,960],pixel-aspect-ratio=1/1 ! '
               'appsink name=s2 emit-signals=true sync=false max-buffers=1 drop=true ')
    p=Gst.parse_launch(desc)
    def frame(sink,i):
        buf=sink.emit('pull-sample').get_buffer()
        with lock:
            target[i]=buf.extract_dup(0,buf.get_size())
            lock.notify_all()
        return Gst.FlowReturn.OK
    for i in range(len(target)): p.get_by_name('s'+str(i)).connect('new-sample',frame,i)
    return p

class Card(socketserver.StreamRequestHandler):
    def handle(self):
        self.connection.settimeout(1)
        if not secrets.compare_digest(self.rfile.readline(64),secret+b'\n'): return
        if not controller.acquire(False): return
        held=0
        sent=presses=0
        since=time.monotonic()
        last=None
        print('Cardputer подключён',flush=True)
        try:
            while True:
                data=self.rfile.read(2)
                if len(data)!=2: break
                state=int.from_bytes(data,'little')
                if not focused: state &= 32768
                for i,key in enumerate(keys):
                    if (state^held)&(1<<i): ui.write(E.EV_KEY,key,(state>>i)&1)
                ui.syn()
                presses += (state & ~held & 1023).bit_count()
                held=state
                if state&32768:
                    with lock:
                        lock.wait_for(lambda: frames[0] is not last,.04)
                        last=frames[0]
                    jpg=last or b''
                    self.wfile.write(len(jpg).to_bytes(4,'little')+jpg)
                    sent+=bool(jpg)
                now=time.monotonic()
                if now-since>=5:
                    mode=f'{sent/(now-since):.1f} кадров/с' if state&32768 else 'геймпад'
                    print(f'Cardputer · {mode} · нажатий {presses} · фокус игры {focused}',flush=True)
                    sent=presses=0
                    since=now
        except OSError: pass
        finally:
            for i,key in enumerate(keys):
                if held&(1<<i): ui.write(E.EV_KEY,key,0)
            ui.syn()
            controller.release()
            print('Cardputer отключён',flush=True)

class TV(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_GET(self):
        path=self.path.split('?')[0]
        if path=='/'+pin+'/jpg':
            with lock:
                frame=frames[1]
            if not frame: return self.send_error(503)
            self.send_response(200)
            self.send_header('Content-Type','image/jpeg')
            self.send_header('Cache-Control','no-store')
            self.send_header('Content-Length',str(len(frame)))
            self.end_headers()
            self.wfile.write(frame)
            return
        if path in ('/'+pin,'/'+pin+'/tv'):
            self.send_response(200)
            self.send_header('Content-Type','text/html')
            self.end_headers()
            self.wfile.write(b"""<!doctype html><body style="margin:0;background:black"><img id="v" style="width:100%;height:100vh;object-fit:contain"><script>
var v=document.getElementById('v');
function refresh(){v.src='/PIN/jpg?'+Date.now()}
v.onload=function(){setTimeout(refresh,20)};
v.onerror=function(){setTimeout(refresh,500)};
v.onclick=function(){document.documentElement.requestFullscreen()};
refresh()</script>""".replace(b"PIN",pin.encode()))
            return
        if self.path not in ('/'+pin+'/mjpeg','/'+pin+'/live'): return self.send_error(404)
        self.connection.settimeout(2)
        self.send_response(200)
        self.send_header('Cache-Control','no-store')
        if self.path=='/'+pin+'/mjpeg':
            self.send_header('Content-Type','text/html')
            self.end_headers()
            self.wfile.write(f"""<title>CardPlay</title><style>body{{margin:0;background:black}}img{{width:100%;height:100%;object-fit:contain}}</style><img onclick="document.documentElement.requestFullscreen()" src="/{pin}/live">""".encode())
            return
        self.send_header('Content-Type','multipart/x-mixed-replace; boundary=frame')
        self.end_headers()
        last=None
        try:
            while True:
                with lock:
                    if not lock.wait_for(lambda: frames[1] is not last,5): return
                    last=frames[1]
                self.wfile.write(b'--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %d\r\n\r\n'%len(last)+last+b'\r\n')
        except OSError: pass

class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True

if __name__=='__main__':
    demo='--demo' in sys.argv
    cfg=Path(__file__).with_name('SD')/'cardplay.txt'
    _,_,ip,key=cfg.read_text().splitlines()[:4]
    secret=key.encode()
    if demo: ip='127.0.0.1'
    source,bus=('videotestsrc is-live=true pattern=ball',None) if demo else ((game_source(),None) if '--rain' in sys.argv else capture())
    if not source: sys.exit('Окно Rain World не найдено')
    if source.startswith('ximagesrc'):
        focused=False
        xid=int(source.split('xid=')[1].split()[0])
        threading.Thread(target=guard_focus,args=(xid,),daemon=True).start()
    pin=secrets.token_hex(5)
    with UInput({E.EV_KEY:keys},name='CardPlay') as ui, Server((ip,9381),Card) as card, ThreadingHTTPServer((ip,9380),TV) as tv:
        for s in (card,tv): threading.Thread(target=s.serve_forever,daemon=True).start()
        print(f'ТВ  http://{ip}:9380/{pin}   (запасной режим: добавь /mjpeg)   Ctrl+C для остановки',flush=True)
        if source.startswith('ximagesrc'):
            from isolated import supervise
            stop=threading.Event()
            worker=threading.Thread(target=supervise,args=(source,lock,frames,stop),daemon=True)
            worker.start()
            try:
                while worker.is_alive(): worker.join(.5)
            except KeyboardInterrupt:
                stop.set()
                worker.join(4)
            sys.exit(0)
        p=pipeline(source)
        p.set_state(Gst.State.PLAYING)
        loop=GLib.MainLoop()
        def error(bus,msg):
            print(msg.parse_error())
            loop.quit()
        watch=p.get_bus()
        watch.add_signal_watch()
        watch.connect('message::error',error)
        GLibUnix.signal_add(0,signal.SIGINT,lambda:loop.quit())
        try: loop.run()
        finally: p.set_state(Gst.State.NULL)

import sys
import socket,threading,io,urllib.request,urllib.error,time
from PIL import Image
import host as h
class Recorder:
    events=[]
    def write(self,kind,key,value):self.events.append((key,value))
    def syn(self):pass
h.ui=Recorder()
h.secret=b'test'
h.pin='12345'
p=h.pipeline(h.game_source() if '--rain' in sys.argv else 'videotestsrc is-live=true pattern=ball')
p.set_state(h.Gst.State.PLAYING)
with h.Server(('127.0.0.1',0),h.Card) as card,h.ThreadingHTTPServer(('127.0.0.1',0),h.TV) as tv:
    for s in (card,tv):threading.Thread(target=s.serve_forever,daemon=True).start()
    url='http://127.0.0.1:%s/'%tv.server_port
    try:urllib.request.urlopen(url+'wrong')
    except urllib.error.HTTPError as e:assert e.code==404
    else:raise AssertionError
    with socket.create_connection(card.server_address,2) as c:
        c.sendall(b'wrong\n')
        assert c.recv(1)==b''
    with socket.create_connection(card.server_address,2) as c,urllib.request.urlopen(url+h.pin+'/live',timeout=2) as stream:
        c.sendall(b'test\n')
        start=time.monotonic()
        for i in range(30):
            c.sendall(b'\x11\x80')
            n=int.from_bytes(c.recv(4,socket.MSG_WAITALL),'little')
            assert 0<n<=24576
            small=Image.open(io.BytesIO(c.recv(n,socket.MSG_WAITALL)))
            small.load()
            assert small.size==(240,134)
            assert stream.readline()==b'--frame\r\n'
            stream.readline()
            length=int(stream.readline().split()[1])
            stream.readline()
            large=Image.open(io.BytesIO(stream.read(length)))
            large.load()
            assert large.size==(960,540)
            stream.readline()
        print('30 frames on both outputs, seconds',time.monotonic()-start)
    time.sleep(.15)
    assert h.ui.events==[(h.E.KEY_UP,1),(h.E.KEY_Z,1),(h.E.KEY_UP,0),(h.E.KEY_Z,0)],h.ui.events
    with socket.create_connection(card.server_address,2) as c:
        c.sendall(b'test\n\x02\x00')
        time.sleep(1.2)
        assert h.ui.events[-2:]==[(h.E.KEY_LEFT,1),(h.E.KEY_LEFT,0)]
    card.shutdown()
    tv.shutdown()
p.set_state(h.Gst.State.NULL)
print('OK')

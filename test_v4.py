import station as s,socket,struct,threading,urllib.request
from viewer import Viewer
E=s.E
for c in ([26,40,19],[51,29,6],[26,13,15]):
 assert s.translate(0,c,0,False)[0]=={E.KEY_UP,E.KEY_Z,E.KEY_LEFTSHIFT}
assert s.translate(4,[52,7],0,False)[0]=={E.KEY_X,E.KEY_RIGHT}
assert s.translate(6,[44,45],0,False)[0]=={E.KEY_PLAYPAUSE,E.KEY_VOLUMEDOWN}
assert s.translate(2,[54,29],0,False)[0]=={E.KEY_LEFT,E.KEY_ENTER}
assert s.translate(1,[26,13],0,True)==({E.BTN_LEFT},0,-13)
class Fake:
 held=set()
 def send(self,p,*args):self.held=p
s.inputs=Fake()
s.h.pin='test4'
with s.h.Server(('127.0.0.1',0),s.Card) as server,s.h.ThreadingHTTPServer(('127.0.0.1',0),Viewer) as tv:
 for obj in [server,tv]:threading.Thread(target=obj.serve_forever,daemon=True).start()
 with socket.create_connection(server.server_address,3) as sock:
    challenge=b'12345678'
    sock.sendall(challenge)
    salt=sock.recv(8,socket.MSG_WAITALL)
    data=b''
    for i in range(500):
        pkt=s.cipher.encrypt(salt+struct.pack('<I',2*i),struct.pack('<III',7,len(data),0),challenge)
        sock.sendall(pkt)
        n=int.from_bytes(sock.recv(2,socket.MSG_WAITALL),'little')
        assert 18<=n<=19400,n
        block=s.cipher.decrypt(salt+struct.pack('<I',2*i+1),sock.recv(n,socket.MSG_WAITALL),challenge)
        data+=block[4:]
        if len(data)==int.from_bytes(block[:4],'little'):break
    assert data==s.catalog
    total=struct.unpack_from('<I',data,4)[0]
    entries=0
    for i in range(total):
        for ptr in struct.unpack_from('<42I',data,8+216*i+48):
            if not ptr:continue
            entries+=1
            base=ptr&0x7fffffff
            for _ in range(1+(ptr>>31)):
                hz,r,pairs=struct.unpack_from('<HBB',data,base)
                assert 30000<=hz<=60000 and 0<r<=3 and 0<pairs<=255
                assert all(0<x<32768 for x in struct.unpack_from('<%dH'%(2*pairs),data,base+4))
                base+=4+4*pairs
    print(total,'profiles',entries,'commands')
 url='http://127.0.0.1:%d/test4'%tv.server_port
 assert b'AudioContext' in urllib.request.urlopen(url).read()
 with urllib.request.urlopen(url+'/audio',timeout=3) as audio:
    assert len(audio.read(5760))==5760
 server.shutdown();tv.shutdown()
 print('IR, controls, browser audio OK')

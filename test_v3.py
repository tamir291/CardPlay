import station as s,socket,struct,threading,time
from PIL import Image
import io
class Fake:
    held=set()
    def send(self,p,*args):self.held=p
s.inputs=Fake()
s.game[0]=s.message("Test")
s.h.focused=True
with s.h.Server(('127.0.0.1',0),s.Card) as server:
 threading.Thread(target=server.serve_forever,daemon=True).start()
 def connect():
    sock=socket.create_connection(server.server_address,3)
    sock.sendall(b'12345678')
    salt=sock.recv(8,socket.MSG_WAITALL)
    return sock,salt
 sock,salt=connect()
 for i in range(25):
    msg=bytes([0,1,0,0,26,13])+bytes(6)
    pkt=s.cipher.encrypt(salt+struct.pack('<I',2*i),msg,b'12345678')
    sock.sendall(pkt)
    n=int.from_bytes(sock.recv(2,socket.MSG_WAITALL),'little')
    assert 18<=n<=19400,n
    data=s.cipher.decrypt(salt+struct.pack('<I',2*i+1),sock.recv(n,socket.MSG_WAITALL),b'12345678')
    a=int.from_bytes(data[:2],'little')
    if i>15:assert a>0
    assert Image.open(io.BytesIO(data[2+a:])).size==(240,134)
    assert s.inputs.held=={s.E.KEY_UP,s.E.KEY_Z}
 sock.sendall(pkt)
 assert not sock.recv(1)
 time.sleep(.15)
 assert s.inputs.held==set()
 sock,salt=connect()
 sock.sendall(pkt)
 assert not sock.recv(1)
 server.shutdown()
print('Encrypted audio, video, input, release and replay tests OK')

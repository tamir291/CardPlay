"""Loopback test. Does not read the user's screen or send keys."""
import io, os, socket, struct, threading
from PIL import Image
import station as s

class Inputs:
    held=set()
    def send(self,pressed,*args):
        self.held=pressed

def jpeg(size,rgb):
    buf=io.BytesIO()
    Image.new('RGB',size,rgb).save(buf,'JPEG')
    return buf.getvalue()

def check():
    s.inputs=Inputs()
    s.h.focused=True
    s.no_game=s.message('Idle')
    wide=Image.new('RGBA',(427,240),'blue')
    wide.paste('lime',(0,0,45,240))
    s.game[:]=[jpeg((240,134),'red'),jpeg((960,540),'white'),wide.tobytes()]
    with s.h.Server(('127.0.0.1',0),s.Card) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        with socket.create_connection(server.server_address,3) as sock:
            challenge=os.urandom(8)
            sock.sendall(challenge)
            salt=sock.recv(8,socket.MSG_WAITALL)
            for i,cast in enumerate((0,128,192,0,128)):
                if i==4:s.game[:]=[None,None,None]
                cmd=bytes([0,cast])+bytes(10)
                sock.sendall(s.cipher.encrypt(salt+struct.pack('<I',2*i),cmd,challenge))
                n=int.from_bytes(sock.recv(2,socket.MSG_WAITALL),'little')
                assert 18<=n<=19400
                data=s.cipher.decrypt(salt+struct.pack('<I',2*i+1),sock.recv(n,socket.MSG_WAITALL),challenge)
                assert data[:2]==bytes(2)
                im=Image.open(io.BytesIO(data[2:]))
                assert im.size==((320,240) if cast else (240,134))
                if i<4:assert im.getpixel((90,90))[2 if cast else 0]>240
                if i in (1,2):
                    # Top and bottom scanlines contain content. The green
                    # edge is visible only in Full mode on this 16:9 input.
                    for y in (0,239):
                        assert im.getpixel((160,y))[2]>240
                        assert im.getpixel((5,y))[1 if i==1 else 2]>240
        server.shutdown()
    noise=Image.frombytes('RGB',(960,540),os.urandom(960*540*3))
    buf=io.BytesIO()
    noise.save(buf,'JPEG',quality=97)
    payload=s.display_jpeg(buf.getvalue())
    assert len(payload)+2560+18<=19400
    assert Image.open(io.BytesIO(payload)).size==(320,240)
    for crop in (False,True):
        raw=os.urandom(427*240*4)
        payload=s.display_jpeg(raw,crop,raw=True)
        assert 0<len(payload)<=19382-2560
        assert Image.open(io.BytesIO(payload)).size==(320,240)
    print('ADV / CYD switching, raw input, Crop / Full, idle and packet limits OK')

if __name__=='__main__':check()

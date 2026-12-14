"""Private 40x14 terminal. Local SSH runs over pipes only, without a listening socket."""
import os,sys,subprocess,tempfile,pty,termios,fcntl,struct,getpass,shlex,time,io
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
sys.path.insert(0,str(Path(__file__).resolve().parent/'vendor'))
import pyte

def local_command(d):
    for k in ('host','client'):
        subprocess.run(['ssh-keygen','-q','-t','ed25519','-N','','-f',str(d/k)],check=True)
    (d/'known').write_text('cardplay '+(d/'host.pub').read_text())
    (d/'config').write_text(f'''HostKey {d}/host
AuthorizedKeysFile {d}/client.pub
UsePAM no
PasswordAuthentication no
KbdInteractiveAuthentication no
DisableForwarding yes
AllowUsers {getpass.getuser()}
PrintMotd no
PrintLastLog no
''')
    return ['ssh','-tt','-F','/dev/null','-i',str(d/'client'),'-o','IdentitiesOnly=yes',
            '-o','UserKnownHostsFile='+str(d/'known'),'-o','StrictHostKeyChecking=yes',
            '-o','ProxyCommand=/usr/bin/sshd -i -f '+shlex.quote(str(d/'config')),'cardplay']

def keystroke(code,mods):
    if code in (79,80,81,82):return b'\x1b['+{79:b'C',80:b'D',81:b'B',82:b'A'}[code]
    if code in (40,41,42,43,44):return {40:b'\r',41:b'\x1b',42:b'\x7f',43:b'\t',44:b' '}[code]
    plain="abcdefghijklmnopqrstuvwxyz1234567890"
    shift="ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()"
    if 4<=code<=39:c=(shift if mods&2 else plain)[code-4]
    elif 45<=code<=56:c=(' _+{}|~:"~<>?' if mods&2 else " -=[]\\#;'\x60,./")[code-44]
    else:return b''
    return (b'\x1b' if mods&4 else b'')+(bytes([ord(c.upper())&31]) if mods&1 else c.encode())

class Terminal:
    def __init__(self):
        self.temp=tempfile.TemporaryDirectory(dir=Path.home())
        target=os.getenv('CARDPLAY_SSH')
        cmd=['ssh','-tt','--',target] if target else local_command(Path(self.temp.name))
        self.fd,slave=pty.openpty()
        fcntl.ioctl(slave,termios.TIOCSWINSZ,struct.pack('HHHH',14,40,0,0))
        self.proc=subprocess.Popen(cmd,stdin=slave,stdout=slave,stderr=slave,start_new_session=True,
                                   env=dict(os.environ,TERM='xterm',LANG='C.UTF-8'))
        os.close(slave)
        os.set_blocking(self.fd,False)
        self.screen=pyte.Screen(40,14)
        self.stream=pyte.ByteStream(self.screen)
        self.font=ImageFont.truetype('/usr/share/fonts/google-noto/NotoSansMono-Regular.ttf',10)
        self.last=set()
        self.image=None
    def read(self,codes,mods):
        for k in codes:
            if k not in self.last:
                b=keystroke(k,mods)
                if b: os.write(self.fd,b)
        self.last=set(codes)
        for _ in range(12):
            try: data=os.read(self.fd,4096)
            except BlockingIOError:break
            except OSError:data=b''
            if not data:
                if self.proc.poll() is not None:self.stream.feed(b'\r\n[Closed. OPT to leave]')
                break
            self.stream.feed(data)
        if not self.screen.dirty and self.image:return self.image
        im=Image.new('RGB',(240,134),'#06131e')
        draw=ImageDraw.Draw(im)
        for y,line in enumerate(self.screen.display):
            draw.text((0,y*9-4),line,fill='#d8f6fa',font=self.font)
        c=self.screen.cursor
        draw.rectangle((c.x*6,c.y*9+8,c.x*6+5,c.y*9+9),fill='#64ffca')
        out=io.BytesIO()
        im.save(out,'JPEG',quality=84)
        self.image=out.getvalue()
        self.screen.dirty.clear()
        return self.image
    def close(self):
        os.close(self.fd)
        self.proc.terminate()
        try:self.proc.wait(1)
        except subprocess.TimeoutExpired:self.proc.kill();self.proc.wait()
        self.temp.cleanup()

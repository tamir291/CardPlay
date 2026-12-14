"""Read-only browser receiver for TVs and other PCs."""
import host as h
import subprocess,socket
PAGE=b'''<!doctype html><html lang="ru"><meta charset="utf-8">
<title>CardPlay Live</title><meta name="viewport" content="width=device-width,initial-scale=1">
<style>
body{margin:0;background:#05090c;color:white;font:16px sans-serif}
#v{display:block;width:100%;height:100vh;object-fit:contain}
nav{position:fixed;bottom:5%;left:50%;transform:translateX(-50%);white-space:nowrap;padding:6px;border-radius:20px;background:#102634e8;transition:opacity .25s}
button{color:white;background:#19374a;border:0;border-radius:14px;padding:12px 17px;font:inherit;cursor:pointer}
button:focus,button:hover{background:#70f9d1;color:#04131a}
#status{position:fixed;top:24px;left:24px}
</style><img id="v" alt=""><div id="status">Connecting...</div>
<nav id="bar"><button id="audio">Sound off</button> <button id="full">Fullscreen</button></nav>
<script>
var v=document.getElementById('v'),statusLabel=document.getElementById('status'),bar=document.getElementById('bar'),btn=document.getElementById('audio');
var timer,ctx=null,reader=null;
function controls(){bar.style.opacity=1;clearTimeout(timer);timer=setTimeout(function(){bar.style.opacity=0},3200)}
function refresh(){v.src='/PIN/jpg?'+Date.now()}
v.onload=function(){statusLabel.textContent='';setTimeout(refresh,5)};
v.onerror=function(){statusLabel.textContent='Waiting for the PC...';setTimeout(refresh,400)};
function full(){if(document.fullscreenElement)document.exitFullscreen();else if(document.documentElement.requestFullscreen) document.documentElement.requestFullscreen();else if(document.documentElement.webkitRequestFullscreen)document.documentElement.webkitRequestFullscreen()}
v.onclick=full;document.getElementById('full').onclick=full;
document.onmousemove=controls;document.ontouchstart=controls;document.onkeydown=function(e){controls();if(e.key==='f')full();if(e.key==='m')btn.click()};
controls();refresh();
</script><script>
function mute(){
 if(reader){reader.cancel();reader=null}
 if(ctx){ctx.close();ctx=null}
 btn.textContent='Sound off'
}
btn.onclick=async function(){
 controls();if(ctx){mute();return}
 try{
 const ac=new AudioContext();ctx=ac;await ac.resume();
 const res=await fetch('/PIN/audio',{cache:'no-store'});
 if(!res.ok||!res.body)throw Error();
 const input=res.body.getReader();reader=input;btn.textContent='Sound on';
 let t=0,left=new Uint8Array(0);
 while(ctx===ac){
  let r=await input.read();if(r.done||ctx!==ac)break;
  let a=new Uint8Array(left.length+r.value.length);a.set(left);a.set(r.value,left.length);
  let size=a.length>>1;left=a.slice(size*2);if(!size)continue;
  let pcm=new Int16Array(a.buffer,0,size),b=ac.createBuffer(1,size,24000),out=b.getChannelData(0);
  for(let i=0;i<size;i++)out[i]=pcm[i]/32768;
  if(t>ac.currentTime+.28)continue;
  let src=ac.createBufferSource();src.buffer=b;src.connect(ac.destination);
  if(t<ac.currentTime)t=ac.currentTime+.055;
  src.start(t);t+=b.duration
 }
 if(ctx===ac)mute();
 }catch(e){mute();btn.textContent='Audio unavailable'}
};
</script></html>'''
class Viewer(h.TV):
    def do_GET(self):
        path=self.path.partition('?')[0]
        if path in ('/'+h.pin,'/'+h.pin+'/tv'):
            self.send_response(200)
            self.send_header('Content-Type','text/html; charset=utf-8')
            self.send_header('Cache-Control','no-store')
            self.send_header('Referrer-Policy','no-referrer')
            self.end_headers()
            self.wfile.write(PAGE.replace(b'PIN',h.pin.encode()))
        elif path=='/'+h.pin+'/audio':
            self.connection.settimeout(2)
            sink=subprocess.check_output(['pactl','get-default-sink'],text=True).strip()
            with subprocess.Popen(['parec','-d',sink+'.monitor','--raw','--format=s16le','--rate=24000','--channels=1','--latency-msec=40'],stdout=subprocess.PIPE) as p:
                try:
                    self.send_response(200)
                    self.send_header('Content-Type','application/octet-stream')
                    self.send_header('Cache-Control','no-store')
                    self.end_headers()
                    while block:=p.stdout.read(1920):self.wfile.write(block)
                except OSError:pass
                finally:p.terminate()
        else:super().do_GET()

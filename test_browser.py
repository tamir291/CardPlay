"""Render both CardPlay pages in an isolated local Firefox profile."""
import os, subprocess, threading, tempfile, queue, sys
from pathlib import Path
import host as h

results=queue.Queue()
h.pin=h.secrets.token_hex(5)
from viewer import Viewer
class Probe(Viewer):
    def do_GET(self):
        if self.path.startswith('/result/'):
            results.put(self.path)
            self.send_response(204)
            self.end_headers()
        elif self.path=='/probe':
            self.send_response(200)
            self.send_header('Content-Type','text/html')
            self.end_headers()
            self.wfile.write(b'''<!doctype html><body><script>
for (let suffix of ["","/mjpeg"]) {
  const iframe=document.createElement("iframe");
  iframe.src="/PIN"+suffix;
  document.body.appendChild(iframe);
  const c=document.createElement("canvas");
  c.width=160; c.height=90;
  const ctx=c.getContext("2d",{willReadFrequently:true});
  let previous="", changes=0, samples=0;
  let timer=setInterval(()=>{
    let img=iframe.contentDocument.querySelector("img");
    if (!img || img.naturalWidth!==960 || img.naturalHeight!==540) return;
    ctx.drawImage(img,0,0,160,90);
    let data=ctx.getImageData(0,0,160,90).data;
    if(!data.some((x,i)=>i%4!==3 && x>60)) return;
    let pixels=data.join(",");
    if (previous && pixels!==previous) changes++;
    previous=pixels;
    if (++samples===20) {
      clearInterval(timer);
      fetch("/result/"+(suffix?"mjpeg":"jpeg")+"/"+changes);
    }
  },100);
}
</script>'''.replace(b'PIN',h.pin.encode()))
        else: super().do_GET()

rain='--rain' in sys.argv
p=h.pipeline(h.game_source() if rain else 'videotestsrc is-live=true pattern=ball')
with h.ThreadingHTTPServer(('127.0.0.1',0),Probe) as server,tempfile.TemporaryDirectory() as profile:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    p.set_state(h.Gst.State.PLAYING)

    r,w=os.pipe()
    browser=subprocess.Popen(['flatpak','run','--instance-id-fd='+str(w),'--filesystem='+profile,'org.mozilla.firefox',
        '--headless','--no-remote','--profile',profile,'http://127.0.0.1:%d/probe'%server.server_port],pass_fds=(w,))
    os.close(w)
    instance=os.read(r,64).decode().strip()
    os.close(r)
    try:
        seen=set()
        for i in range(2):
            line=results.get(timeout=35)
            print(line,flush=True)
            _,_,mode,changes=line.split('/')
            seen.add(mode)
            if mode=="jpeg": assert int(changes)>0
        assert seen=={'jpeg','mjpeg'}
    finally:
        if instance.isdigit(): subprocess.run(['flatpak','kill',instance])
        else: browser.terminate()
        browser.wait(timeout=8)
        server.shutdown()
        p.set_state(h.Gst.State.NULL)

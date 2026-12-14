"""Keep X11 errors inside the capture worker when Proton unmaps the window."""
import subprocess,sys,time,threading,struct,os
from pathlib import Path

def stream(source):
    import host as h
    frames=[None,None,None]
    p=h.pipeline(source,frames)
    p.set_state(h.Gst.State.PLAYING)
    last=None
    try:
        while True:
            with h.lock:
                if not h.lock.wait_for(lambda:frames[0] is not last and all(frames),3):
                    return
                last,big,raw=frames
            sys.stdout.buffer.write(struct.pack('<III',len(last),len(big),len(raw))+last+big+raw)
            sys.stdout.buffer.flush()
    finally: p.set_state(h.Gst.State.NULL)

def supervise(source,lock,frames,stop):
    xid=source.split('xid=')[1].split()[0]
    while not stop.is_set():
        info=subprocess.run(['xwininfo','-id',xid],capture_output=True,env={**os.environ,'LC_ALL':'C'})
        if info.returncode: return
        if b'IsViewable' not in info.stdout:
            stop.wait(.5)
            continue
        with subprocess.Popen([sys.executable,__file__,source],stdout=subprocess.PIPE) as worker:
            try:
                while not stop.is_set():
                    header=worker.stdout.read(12)
                    if len(header)!=12: break
                    a,b,c=struct.unpack('<III',header)
                    if a>100000 or b>3000000 or not 32*960<=c<=960*960 or c%960: break
                    data=worker.stdout.read(a+b+c)
                    if len(data)!=a+b+c: break
                    with lock:
                        frames[:]=[data[:a],data[a:a+b],data[a+b:]][:len(frames)]
                        lock.notify_all()
            finally:
                worker.terminate()
        stop.wait(.5)

if __name__=='__main__': stream(sys.argv[1])

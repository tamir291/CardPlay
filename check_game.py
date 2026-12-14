import host,io,time
from PIL import Image,ImageStat
source=host.game_source()
print(source)
p=host.pipeline(source)
p.set_state(host.Gst.State.PLAYING)
try:
    last=None
    sizes=[]
    start=time.monotonic()
    for i in range(60):
        with host.lock:
            assert host.lock.wait_for(lambda: host.frames[0] is not last and host.frames[1],3)
            last,big=host.frames
        sizes.append(len(last))
    print(len(sizes),'frames',time.monotonic()-start,'s, max bytes',max(sizes))
    for b in [last,big]:
        im=Image.open(io.BytesIO(b))
        print(im.size,ImageStat.Stat(im).stddev)
finally:p.set_state(host.Gst.State.NULL)

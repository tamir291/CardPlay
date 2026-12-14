from terminal import *
t=Terminal()
try:
 time.sleep(1.2);t.read([],0)
 print('started',t.proc.poll(),len(t.image))
 if t.proc.poll()!=None:print(t.screen.display[:4])
 for code in (8,6,11,18,44,30,31,32,40):
  t.read([code],0);t.read([],0)
 time.sleep(.4); t.read([],0)
 assert any(s.strip()=='123' for s in t.screen.display)
 print('SSH input/output OK')
finally:t.close()

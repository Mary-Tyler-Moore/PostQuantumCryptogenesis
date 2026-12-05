"""M8 live X11 exact settled-image and educational-control verification."""
from pathlib import Path
import runpy,time,json
l=runpy.run_path(str(Path(__file__).with_name('check_display.py')),run_name='library');a=l['a'];P=l['PROJECT'];tap=l['tap'];text=l['text_is'];capture=l['capture'];read=l['read_number'];results={}
def wait(name,pred,timeout=180):
 end=time.monotonic()+timeout
 while time.monotonic()<end:
  time.sleep(.25);r=capture(name)
  if pred(r):return r
 raise AssertionError(name)
def match(r,file):
 e=(P/'build/host/scenes'/file).read_bytes().split(b'\n',3)[3];pal=[(0,0,0),(0,255,255),(255,146,0),(255,255,255)]
 return all(tuple(r[((y+40)*320+x+32)*3:((y+40)*320+x+32)*3+3])==pal[e[y*256+x]] for y in range(128) for x in range(256))
def settled(file,name,count,edges):
 r=wait(name,lambda r:text(r,'READY',1,25) and match(r,file))
 m=l['metrics'](r);assert m['queue']==0 and m['dma_failures']==0
 assert read(r,8,21,3)==count and read(r,21,21,3)==edges
 m.update(points=count,edges=edges);results[name]=m;(a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n');print('PASS',name,json.dumps(m),flush=True);return r
def labs():tap('s');assert text(capture('labs-menu'),'B6 CUBE / FIG6',5,5)
def signed(r,x,y):
 table={l['patterns'][c]:c for c in ' -0123456789'}
 return int(''.join(table[l['glyph'](r,320,x+i,y)] for i in range(5)).strip())
l['xd']('windowactivate','--sync',a.window);tap('Tab');time.sleep(.7);tap('Up');tap('a');assert text(capture('menu'),'B6 CUBE / FIG6',5,5);tap('a');settled('cox-0-0.pgm','b6-cube',64,192)
rec=l['Recording']();rec.start()
try:
 time.sleep(1.5);tap('Right');settled('cox-0-1.pgm','b6-action1',64,192);time.sleep(2)
 tap('Left');settled('cox-0-0.pgm','b6-action-restored',64,192);time.sleep(2)
finally:rec.stop()
labs();tap('Down');tap('a');settled('cox-strip-edges.pgm','b6-strip',61,108)
tap('d');settled('cox-strip-points.pgm','b6-strip-points',61,0);tap('d');settled('cox-strip-edges.pgm','b6-strip-restored',61,108)
# Finite root extensions, each distinct from E6 weight-lattice strip/E8 twelvefold.
for item,object_,count in [(2,1,72),(3,2,72),(4,3,48),(5,4,240)]:
 labs();tap('Down');tap('a');settled(f'cox-{object_}-0.pgm',f'roots-{item}',count,0)
 tap('Right');settled(f'cox-{object_}-1.pgm',f'roots-{item}-action',count,0)
labs();tap('Down');tap('a');r=wait('lwe',lambda r:text(r,'READY',1,25) and text(r,'SCALAR LWE',1,2))
assert read(r,10,6,2)==16 and read(r,22,6,2)==15 and signed(r,32,8)==19 and read(r,10,8,2)==2
assert read(r,7,17,2)==1 and read(r,2,14,2)==3
results['toy-lwe']=l['metrics'](r)
tap('d');tap('d');tap('Left');r=wait('lwe-no-error',lambda r:text(r,'READY',1,25) and signed(r,21,3)==0);assert read(r,10,6,2)==15 and read(r,10,8,2)==1
# q editable separately: reset, select q, decrement to16.
tap('a');tap('d');tap('d');tap('d');tap('Left');wait('lwe-q16',lambda r:text(r,'READY',1,25) and read(r,3,3,2)==16)
labs();tap('Down');tap('a');r=wait('nearest',lambda r:text(r,'READY',1,25) and text(r,'NEAREST LATTICE POINT',1,2))
assert signed(r,13,21)==1 and signed(r,19,21)==1 and read(r,30,21,4)==17
results['nearest']=l['metrics'](r)
tap('d');r=wait('nearest-equivalent',lambda r:text(r,'READY',1,25) and text(r,'B1(20,0) B2(26,18) SAME LATTICE',1,26));assert signed(r,13,21)==0 and signed(r,19,21)==1 and signed(r,19,3)==26 and signed(r,25,3)==18 and read(r,30,21,4)==17
# Pending view change, then settle the final selected B6 cube.
labs();tap('Down');tap('a');tap('Right');tap('s');tap('a');settled('cox-0-0.pgm','pending-final-cube',64,192)
(a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n');print('PASS M8 exact finite/strip/root images, all action poses, toy LWE wrap/candidates/q/error, nearest/equivalent basis and pending navigation',flush=True)

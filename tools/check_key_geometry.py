"""M6 exact-ROM live X11 checks and point-to-source capture; private output only."""
from pathlib import Path
import runpy,time,json
l=runpy.run_path(str(Path(__file__).with_name('check_display.py')),run_name='library');a=l['a'];tap=l['tap'];capture=l['capture'];text=l['text_is'];read=l['read_number'];P=l['PROJECT'];results={}
fixtures=json.loads((P/'tests/fixtures/m06.json').read_text())['fixtures']
KEYS={f['id']:f for f in fixtures}
def wait(name,predicate,timeout=100):
 end=time.monotonic()+timeout
 while time.monotonic()<end:
  time.sleep(.2);r=capture(name)
  if predicate(r):return r
 raise AssertionError(('timeout',name))
def match(rgb,file):
 pixels=(P/'build/host/scenes'/file).read_bytes().split(b'\n',3)[3];palette=[(0,0,0),(0,255,255),(255,146,0),(255,255,255),(255,0,255)]
 return all(tuple(rgb[((y+40)*320+x+32)*3:((y+40)*320+x+32)*3+3])==palette[pixels[y*256+x]] for y in range(128) for x in range(256))
def settled(f,scene,name):
 def good(r):return text(r,f,1,2) and text(r,'READY',1,25) and match(r,f'key-{f}-{scene}.pgm') and l['metrics'](r)['queue']==0
 r=wait(name,good);m=l['metrics'](r);assert m['dma_failures']==0;results[name]=m
 (a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n');print('PASS',name,json.dumps(m),flush=True);return r
def signed(rgb,x,y):
 patterns={l['patterns'][c]:c for c in ' -0123456789'}
 return int(''.join(patterns[l['glyph'](rgb,320,x+i,y)] for i in range(5)).strip())
def source(layer,point,name):
 r=wait(name,lambda r:text(r,'DISPOSABLE LAB / COEFF CENTERED',1,4) and read(r,7,5,1)==layer+1 and read(r,18,5,2)==point)
 comp,start=point//32,(point%32)*8;expected=KEYS['ACVP-1-1']['centered'][layer][comp][start:start+8]
 for i in range(8):assert read(r,6,7+i,1)==comp and read(r,16,7+i,3)==start+i and signed(r,28,7+i)==expected[i]
 assert text(r,'KEYS 800/800 1632/1632 PASS',1,21)
 print('PASS',name,expected,flush=True);return r
def options():tap('Return');assert text(capture('options'),'SETTINGS / deterministic lab',1,4)
def field(n):
 # Reset focus by moving up from known current field supplied by caller.
 for _ in range(n):tap('Down')
def root(index):
 l['xd']('windowactivate','--sync',a.window);tap('Tab');time.sleep(.7)
 for _ in range((14-index)%14):tap('Up')
 tap('a')
l['xd']('windowactivate','--sync',a.window);tap('Tab');time.sleep(.7);tap('Up');tap('Up');tap('Up');tap('a')
settled('ACVP-1-1','initial','initial-overlay')
rec=l['Recording']();rec.start()
try:
 time.sleep(1.5);tap('Up');settled('ACVP-1-1','0','overlay-point32');time.sleep(1.7)
 tap('a');source(0,32,'secret-source32');time.sleep(2)
 tap('d');source(1,32,'error-source32');time.sleep(2)
 tap('d');source(2,32,'public-source32');time.sleep(2)
finally:rec.stop()
# Point31/32 boundary, preserve camera/selection on return.
tap('Left');source(2,31,'source-point31');tap('Right');source(2,32,'source-point32-again');tap('d');source(0,32,'secret-again');tap('s');settled('ACVP-1-1','0','return-overlay')
# Settings focus starts0. Modes preserve axes/scale, point selection and keys.
options();tap('Right');tap('s');settled('ACVP-1-1','1','side-by-side')
options();tap('Right');tap('s');settled('ACVP-1-1','2','orbit256')
options();tap('Right');tap('s');settled('ACVP-1-1','3','orbit512')
options();tap('Right');tap('s');settled('ACVP-1-1','4','radial-encoding')
options();tap('Right');tap('s');settled('ACVP-1-1','5','fingerprint-encoding')
# Restore overlay, normalized scale then shared quantitative defaults.
options();tap('Right');field(2);tap('Right');tap('s');settled('ACVP-1-1','normal','normalized')
options();tap('d');tap('s');settled('ACVP-1-1','0','shared-restored')
# Change camera and layer with transfers pending; settle on public, angle16.
options();field(2);tap('Right');tap('s');tap('d');tap('d')
settled('ACVP-1-1','rotated','pending-camera-layer')
# Independent rotation retains distinct angles; C returns to shared settings.
options();tap('Up');tap('Right');tap('Down');tap('Right');tap('s');wait('independent',lambda r:text(r,'INDEP',32,26) and text(r,'READY',1,25))
options();tap('d');tap('s');tap('d');settled('ACVP-1-1','0','quantitative-reset')
# Focus stays4. Two fields down selects fixture. Switch while redraw pending.
options();field(2);tap('Right');wait('native-z0-ready',lambda r:text(r,'NATIVE-Z0',1,2) and text(r,'SETTINGS / deterministic lab',1,4));tap('s');settled('NATIVE-Z0','0','native-z0')
options();tap('Right');wait('native-z1-ready',lambda r:text(r,'NATIVE-Z1',1,2) and text(r,'SETTINGS / deterministic lab',1,4));tap('s');settled('NATIVE-Z1','0','native-z1-control')
options();tap('Right');wait('official-ready',lambda r:text(r,'ACVP-1-1',1,2) and text(r,'SETTINGS / deterministic lab',1,4));tap('s');settled('ACVP-1-1','0','regenerated-official')
tap('a');source(0,32,'regenerated-source32');tap('s');settled('ACVP-1-1','0','final-overlay')
# End clears caches. Existing M5 and representative earlier views remain usable.
tap('s');assert text(capture('end-root'),'Cryptogenesis laboratory',6,4)
root(10);r=wait('m5-results',lambda r:text(r,'DONE: photograph results',1,22));assert read(r,5,6,3)==800 and read(r,5,7,4)==1632
results['keygen']={key:read(r,24,y,8) for key,y in [('keygen_vblanks',15),('comparison_vblanks',16),('display_hash_vblanks',17)]};results['keygen'].update(stack_watermark_bytes=read(r,7,20,4),free_heap_bytes=read(r,24,20,5))
# Active M5 session -> M6 without rerunning keygen.
tap('Down');settled('ACVP-1-1','initial','active-m5-to-geometry')
for index,name in [(0,'lattice'),(1,'wireframe'),(4,'coefficient'),(5,'modular'),(7,'noise'),(8,'ntt')]:
 root(index);wait(name,lambda r:text(r,'READY',1,25))
 if index==8:tap('d');wait('inverse-ntt',lambda r:text(r,'READY',1,25) and text(r,'INV',1,2))
root(2);assert text(capture('display-menu'),'Display tests',7,4)
(a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n');print('PASS M6 independent settled pixels, point32 values, boundaries, settings, pending transfers, distinct fixtures, z control, retained-key checks and earlier paths',flush=True)

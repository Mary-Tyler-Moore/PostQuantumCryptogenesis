"""Check the exact M4 release in a live BlastEm X11 window and record stages.
Requires the public host-test fixtures. Direct --output to a fresh private dir.
Do not play clips or change window focus during synthetic controller input.
"""
from pathlib import Path
import runpy,time,json
l=runpy.run_path(str(Path(__file__).with_name('check_display.py')),run_name='library');a=l['a'];tap=l['tap'];capture=l['capture'];text=l['text_is'];read=l['read_number'];metrics=l['metrics'];P=l['PROJECT'];results={}
butterflies=json.loads((P/'tests/fixtures/m04-butterflies.json').read_text())
def signed(rgb,x,y):
 chars={l['patterns'][c]:c for c in ' -0123456789'};return int(''.join(chars[l['glyph'](rgb,320,x+i,y)] for i in range(5)).strip())
def root(choice):
 l['xd']('windowactivate','--sync',a.window);tap('Tab');time.sleep(.6)
 for _ in range((12-choice)%12):tap('Up')
 assert text(capture('root-selected'),'>',3,7+(choice%7)*2)
 tap('a')
def match(rgb,file):
 e=(P/'build/host/scenes'/file).read_bytes().split(b'\n',3)[3];palette=[(0,0,0),(0,255,255),(255,146,0),(255,255,255)]
 for y in range(128):
  for x in range(256):
   k=((y+40)*320+x+32)*3
   if tuple(rgb[k:k+3])!=palette[e[y*256+x]]:return False
 return True
def settled(name,file):
 deadline=time.monotonic()+60
 while time.monotonic()<deadline:
  time.sleep(.25);rgb=capture(name)
  if text(rgb,'READY',1,25) and match(rgb,file):
   m=metrics(rgb)
   if m['queue']==0 and m['dma_failures']==0:
    results[name]=m;(a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n');print('PASS',name,json.dumps(m),flush=True);return rgb
 raise AssertionError(('Did not settle',name))
def ntt_pose(inverse,stage,ordinal,name):
 rgb=settled(name,f'ntt-{inverse}-{stage}-{ordinal}.pgm');b=next(b for b in butterflies if (b['inverse'],b['stage'],b['ordinal'])==(inverse,stage,ordinal))
 assert read(rgb,23,2,1)==stage+1 and read(rgb,32,2,3)==ordinal
 for key,x,y,width in [('i',3,3,3),('j',10,3,3),('z',17,3,4),('in0',4,21,4),('in1',10,21,4),('out0',20,21,4),('out1',26,21,4)]:assert read(rgb,x,y,width)==b[key],(name,key)
 return rgb
root(7);rgb=settled('histogram-eta2','noise-2.pgm');assert signed(rgb,12,3)==11 and read(rgb,31,3,5)==980
assert text(rgb,'N=256',27,2)
tap('d');rgb=settled('histogram-eta3','noise-3.pgm');assert signed(rgb,12,3)==70 and read(rgb,31,3,5)==1416
tap('s');tap('s');settled('histogram-resume','noise-3.pgm');tap('d');tap('a');settled('histogram-resample','noise-2.pgm')
root(8);ntt_pose(0,0,0,'forward-stage1')
rec=l['Recording']();rec.start()
try:
 time.sleep(1.7);tap('Right');ntt_pose(0,1,0,'forward-stage2');time.sleep(1.5)
 tap('Right');ntt_pose(0,2,0,'forward-stage3');time.sleep(1.5)
 tap('Up');ntt_pose(0,2,1,'forward-butterfly1');time.sleep(2)
finally:rec.stop()
tap('Down');tap('Left');ntt_pose(0,1,0,'back-stage2')
tap('d');ntt_pose(1,0,0,'inverse-stage1')
for _ in range(6):tap('Right')
ntt_pose(1,6,0,'inverse-stage7-normalized')
for key in ['Left','Left','Right','Up','Return','s']:tap(key)
ntt_pose(1,5,1,'pending-final')
tap('a');ntt_pose(1,0,0,'inverse-first')
root(9);deadline=time.monotonic()+240
while True:
 time.sleep(.5);rgb=capture('m4-results')
 if text(rgb,'DONE: photograph all rows',1,24):break
 assert time.monotonic()<deadline,'M4 suite timed out'
assert text(rgb,'PASS',8,5) and read(rgb,21,6,3)==26
assert text(rgb,'PASS',29,7)
t={key:read(rgb,27,row,9) for key,row in [('schoolbook_x4_vblanks',9),('ntt_full_x4_vblanks',10),('shake64_x4_vblanks',12),('shake32_x4_vblanks',13),('empty_poll_x4_vblanks',15)]}
t.update(timer_check_vblanks=read(rgb,30,16,6),schoolbook_sum=read(rgb,1,19,9),ntt_sum=read(rgb,15,19,9),stack_watermark_bytes=read(rgb,7,20,5),free_heap_bytes=read(rgb,26,20,5))
assert t['schoolbook_sum']==t['ntt_sum']==421908 and t['timer_check_vblanks']>=2
assert t['ntt_full_x4_vblanks']>0 and t['shake32_x4_vblanks']>0
(a.output/'timing.json').write_text(json.dumps(t,indent=2)+'\n')
tap('s');tap('s');assert text(capture('results-resume'),'DONE: photograph all rows',1,24)
# Earlier pages: enter preserved M3 inspector and one M2 view, no long suite rerun.
root(4);deadline=time.monotonic()+30
while True:
 time.sleep(.3);rgb=capture('m3-regression')
 if text(rgb,'READY',1,25):break
 assert time.monotonic()<deadline
assert read(rgb,14,3,4)==3328 and text(rgb,'0xD00',33,3)
root(0);deadline=time.monotonic()+30
while True:
 time.sleep(.3);rgb=capture('m2-regression')
 if text(rgb,'READY',1,25):break
 assert time.monotonic()<deadline
assert text(rgb,'SQUARE SEED',1,2)
root(2);assert text(capture('display-menu'),'Display tests',7,4)
print('PASS M4 exact images, butterfly values, stage replay, pending navigation, compact suite, timings and earlier menus',json.dumps(t),flush=True)

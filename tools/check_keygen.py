"""Check M5 generated keys, replayed stages and navigation in live BlastEm.
Run against the exact release with a fresh private output directory.
"""
from pathlib import Path
import runpy,time,json
l=runpy.run_path(str(Path(__file__).with_name('check_display.py')),run_name='library')
a=l['a'];tap=l['tap'];capture=l['capture'];text=l['text_is'];read=l['read_number'];P=l['PROJECT']
cases=json.loads((P/'tests/fixtures/m05.json').read_text());cases=[cases[0],cases[-2],cases[-1]];results={}
def wait(name,predicate,timeout=100):
 end=time.monotonic()+timeout
 while time.monotonic()<end:
  time.sleep(.25);rgb=capture(name)
  if predicate(rgb):return rgb
 raise AssertionError(('Timeout',name))
def read_string(rgb,x,y,width):
 chars={l['patterns'][c]:c for c in ' -0123456789ABCDEF'}
 return ''.join(chars[l['glyph'](rgb,320,x+i,y)] for i in range(width))
def panel(f,name):
 c=cases[f];rgb=wait(name,lambda r:text(r,'DONE: photograph results',1,22))
 assert text(rgb,c['id'],1,4) and read(rgb,5,6,3)==800 and read(rgb,5,7,4)==1632
 assert text(rgb,'PASS',16,6) and text(rgb,'PASS',16,7)
 for key,row in [('ek',12),('dk',13)]:assert read_string(rgb,5,row,16)==c['digests'][key][:16].upper()
 t={k:read(rgb,24,y,8) for k,y in [('keygen_vblanks',15),('comparison_vblanks',16),('display_hash_vblanks',17),('draw_vblanks',18)]}
 t.update(stack_watermark_bytes=read(rgb,7,20,4),free_heap_bytes=read(rgb,24,20,5),fixture=c['id'],ek_digest_prefix=c['digests']['ek'][:16],dk_digest_prefix=c['digests']['dk'][:16],ek_matching_bytes=800,dk_matching_bytes=1632)
 results[name]=t;print('PASS',name,json.dumps(t),flush=True)
 (a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n');return rgb
def snapshot(stage,component,row,col,index,name):
 c=cases[0];names=['s','s_ntt','e','e_ntt','matrix','product','sum','public'];values=c['snapshots'][names[stage]]
 expected=values[row][col][index] if stage==4 else values[component if stage<4 else row][index]
 if stage in (0,2) and expected>1664:expected-=3329
 def ready(rgb):
  return text(rgb,'Snapshot replay; keys unchanged',1,19) and not text(rgb,'REPLAYING FIXTURE...',1,21) and read(rgb,7,8,1)==stage and read(rgb,17,8,1)==component and read(rgb,5,10,1)==row and read(rgb,17,10,1)==col and read(rgb,21,12,3)==index
 rgb=wait(name,ready)
 actual=int(read_string(rgb,9,14,5).strip()) if stage in (0,2) else read(rgb,9,14,4)
 assert actual==expected,(name,expected,actual)
 print('PASS',name,'value',actual,flush=True);return rgb
l['xd']('windowactivate','--sync',a.window);tap('Tab');time.sleep(.8);tap('Up');tap('Up');tap('Up');tap('Up');assert text(capture('selected-menu'),'ML-KEM-512 key generation',6,13);tap('a')
panel(0,'official-results');tap('a');snapshot(4,0,0,1,0,'matrix-01')
rec=l['Recording']();rec.start()
try:
 time.sleep(2);rec.mark('matrix-10');tap('d');snapshot(4,1,1,0,0,'matrix-10');time.sleep(2.2)
 rec.mark('matrix-01');tap('d');snapshot(4,0,0,1,0,'matrix-restored');time.sleep(2.2)
finally:rec.stop()
tap('Right');snapshot(4,0,0,1,1,'matrix-index1');tap('Up');snapshot(4,0,0,1,17,'matrix-index17');tap('Down');snapshot(4,0,0,1,1,'matrix-index1-return');tap('Left');snapshot(4,0,0,1,0,'matrix-index0')
for stage in [5,6,7,0,1,2,3]:tap('a');snapshot(stage,0,0,1,0,f'stage-{stage}')
tap('d');snapshot(3,1,1,0,0,'error-component1');tap('s');panel(0,'after-browsing')
tap('d');panel(1,'native-z0');tap('d');panel(2,'native-z1')
# Ending clears outputs, workspace and snapshot; re-enter reproduces official case.
tap('Return');assert text(capture('end-menu'),'Cryptogenesis laboratory',6,4)
tap('a');panel(2,'rerun-after-session-end');tap('d');panel(0,'official-rerun')
# Affected root paging and earlier menu/inspector access, no full old-suite rerun.
tap('s');tap('Up');assert text(capture('m4-menu'),'M4 tests/timing',6,11)
tap('Up');tap('a');wait('m4-inspector',lambda r:text(r,'READY',1,25));tap('Return')
# root index 8 -> 4
for _ in range(4):tap('Up')
tap('a');wait('m3-inspector',lambda r:text(r,'READY',1,25));tap('Return');tap('Up');tap('Up');tap('a')
assert text(capture('m1-menu'),'Display tests',7,4)
print('PASS M5 full on-console comparisons, digest prefixes, all stages, asymmetric matrix, index movement, fixture changes, replay/exit/rerun and earlier menus',flush=True)

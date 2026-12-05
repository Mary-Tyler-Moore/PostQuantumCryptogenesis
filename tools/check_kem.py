"""Check actual M7 stage results, fingerprints and generated ciphertext export."""
from pathlib import Path
import runpy,time,json
l=runpy.run_path(str(Path(__file__).with_name('check_display.py')),run_name='library');a=l['a'];P=l['PROJECT'];tap=l['tap'];text=l['text_is'];capture=l['capture'];read=l['read_number'];lab=json.loads((P/'tests/fixtures/m07.json').read_text())['lab']
def wait(name,pred,timeout=120):
 end=time.monotonic()+timeout
 while time.monotonic()<end:
  time.sleep(.25);r=capture(name)
  if pred(r):return r
 raise AssertionError(name)
def chars(r,x,y,n):
 table={l['patterns'][c]:c for c in '0123456789ABCDEF'}
 return ''.join(table[l['glyph'](r,320,x+i,y)] for i in range(n))
l['xd']('windowactivate','--sync',a.window);tap('Tab');time.sleep(.7);tap('Up');tap('Up');tap('a')
assert text(capture('initial'),'KEM-ACVP-1-1',1,4)
tap('a');wait('generated',lambda r:text(r,'KEYS PASS',22,6))
tap('a');wait('encapsulated',lambda r:text(r,'C768 K32 PASS',22,7))
tap('a');wait('decapsulated',lambda r:text(r,'K32 PASS',22,8))
rec=l['Recording']();rec.start()
try:
 time.sleep(1);tap('a');r=wait('valid-results',lambda r:text(r,'32/32 MATCH',22,9));time.sleep(2)
 for x in [1,21]:assert chars(r,x,17,16)==lab['fingerprints'][0].upper()
 # Both independently rendered glyph patterns must be pixel-identical.
 for y in range(17*8,22*8):
  assert r[(y*320+8)*3:(y*320+17*8)*3]==r[(y*320+21*8)*3:(y*320+37*8)*3]
 tap('d');wait('modified-results',lambda r:text(r,'32/32 PASS',10,12));time.sleep(2)
 tap('s');wait('valid-return',lambda r:text(r,'32/32 MATCH',22,9));time.sleep(1)
finally:rec.stop()
r=capture('timings');measure={name:read(r,x,12,8) for name,x in [('keygen_vblanks',1),('encaps_vblanks',13),('decaps_vblanks',25)]}
measure.update(stack_watermark_bytes=[read(r,x,14,5) for x in [1,13,25]],workspace_bytes=[3626,4458,4458],free_heap_bytes=read(r,30,23,5),source='BlastEm',secret_full_compare=32,ciphertext_full_compare=768)
(a.output/'results.json').write_text(json.dumps(measure,indent=2)+'\n')
# Read all768 bytes from actual generated RAM through the ROM's hex display.
# Never substitute the expected fixture bytes for this interop artifact.
tap('Right');cipher=bytearray()
for page in range(6):
 r=wait(f'cipher-page-{page}',lambda r:text(r,'GENERATED CIPHERTEXT HEX PAGE',1,6) and read(r,32,6,1)==page)
 for row in range(8):cipher.extend(bytes.fromhex(chars(r,3,9+row,32)))
 if page<5:tap('Right')
assert len(cipher)==768 and cipher==bytes.fromhex(lab['c'])
(a.output/'rom-ciphertext.bin').write_bytes(cipher);tap('s');tap('s');assert text(capture('ended'),'Cryptogenesis laboratory',6,4)
print('PASS M7 generated keys, independent C768/K32, host-ciphertext decapsulation, full32 match, separate modified-fixture answer, identical fingerprints, actual ciphertext export and session exit',json.dumps(measure),flush=True)

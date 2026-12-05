"""M3 exact-release BlastEm inspector, arithmetic and modular-lab checks.
Uses the existing live X11 capture path. Generate host fixtures first.
Raw captures must be directed to a private output directory.
"""
from pathlib import Path
import runpy,time,json
lib=runpy.run_path(str(Path(__file__).with_name('check_display.py')),run_name='capture_library')
a=lib['a'];tap=lib['tap'];capture=lib['capture'];text_is=lib['text_is'];read=lib['read_number'];metrics=lib['metrics'];PROJECT=lib['PROJECT']
results={}
def signed(rgb,x,y,width=5):
    chars={lib['patterns'][c]:c for c in ' -0123456789'}
    return int(''.join(chars[lib['glyph'](rgb,320,x+i,y)] for i in range(width)).strip())
def match(rgb,file,heat=False):
    expected=(PROJECT/'build/host/scenes'/file).read_bytes().split(b'\n',3)[3]
    palette={0:(0,0,0),1:(0,255,255),2:(255,146,0),3:(255,255,255)}
    # Palette-independent heatmap layout comparison: each scalar color band must
    # have one distinct RGB value everywhere; selected border must be white.
    if heat:
        for y in range(128):
            for x in range(256):
                c=expected[y*256+x]
                if c>=4 and c not in palette:
                    k=((y+40)*320+x+32)*3;palette[c]=tuple(rgb[k:k+3])
        if len(set(palette.values()))!=len(palette):return False
    for y in range(128):
        for x in range(256):
            k=((y+40)*320+x+32)*3
            if tuple(rgb[k:k+3])!=palette[expected[y*256+x]]:return False
    return True

def settled(name,file=None,heat=False):
    deadline=time.monotonic()+60
    while time.monotonic()<deadline:
        time.sleep(.25);rgb=capture(name)
        if text_is(rgb,'READY',1,25) and (file is None or match(rgb,file,heat)):
            values=metrics(rgb)
            if values['queue']==0 and values['dma_failures']==0:
                results[name]=values;(a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n');print('PASS',name,json.dumps(values),flush=True);return rgb
    raise AssertionError(('Did not settle',name))
def coeff(rgb,i,v,center,packed):
    assert read(rgb,5,3,3)==i and read(rgb,14,3,4)==v
    assert signed(rgb,23,3)==center
    assert text_is(rgb,'0x'+format(v,'03X'),33,3)
    assert text_is(rgb,packed,24,21)
def root(choice):
    tap('Tab');time.sleep(.6)
    for _ in range(choice):tap('Down')
    assert text_is(capture('root-selected'),'>' ,3,7+choice*2)
    tap('a')
lib['xd']('windowactivate','--sync',a.window)
root(4);rgb=settled('bars-zero','polynomial-0.pgm');coeff(rgb,0,3328,-1,'00 1D 00')
rec=lib['Recording']();rec.start()
try:
    time.sleep(1.8);tap('Right');rgb=settled('bars-one','polynomial-8.pgm');coeff(rgb,1,1,1,'00 1D 00');time.sleep(1.2)
    tap('Down');rgb=settled('bars-last','polynomial-1.pgm');coeff(rgb,255,1665,-1664,'80 16 68');time.sleep(2.5)
finally:rec.stop()
tap('a');settled('canonical-last','polynomial-6.pgm');tap('a');settled('centered-last','polynomial-1.pgm')
tap('d');rgb=settled('heatmap-last','polynomial-4.pgm',True);coeff(rgb,255,1665,-1664,'80 16 68')
tap('Up');rgb=settled('heatmap-zero','polynomial-7.pgm',True);coeff(rgb,0,3328,-1,'00 1D 00')
for _ in range(15):tap('Right')
rgb=settled('heatmap-fifteen','polynomial-2.pgm',True);assert read(rgb,5,3,3)==15
tap('Right');rgb=settled('heatmap-sixteen','polynomial-3.pgm',True);assert read(rgb,5,3,3)==16
tap('s');rgb=capture('menu-from-heatmap')
assert not any(rgb[i]!=rgb[i+1] or rgb[i+1]!=rgb[i+2] for i in range(0,len(rgb),3)), 'Heatmap palette leaked into menu'
tap('s');settled('resume-sixteen','polynomial-3.pgm',True)
# Coalesce rapid index/view requests, including a menu round-trip in flight.
for key in ['Left','Left','Right','Down','d','Return','s']:tap(key)
rgb=settled('rapid-final','polynomial-1.pgm');coeff(rgb,255,1665,-1664,'80 16 68')
root(5);rgb=settled('lab-wrap','lab-0.pgm');assert read(rgb,13,21,3)==5
for _ in range(10):tap('Left')
rgb=settled('lab-negative');assert signed(rgb,9,3)==-5 and read(rgb,13,21,3)==7
tap('Up');rgb=settled('lab-modulus');assert read(rgb,3,3,2)==13 and read(rgb,13,21,3)==8
tap('d');settled('lab-reset','lab-0.pgm')
tap('a');settled('circle-five','lab-1.pgm');tap('d');settled('circle-six','lab-2.pgm')
tap('a');rgb=settled('powers-three','lab-3.pgm');assert read(rgb,15,21,3)==5
tap('d');rgb=settled('powers-four','lab-4.pgm');assert read(rgb,15,21,3)==1
tap('a');rgb=settled('inverse-five','lab-5.pgm');assert read(rgb,23,21,3)==5
tap('d');rgb=settled('inverse-six','lab-6.pgm');assert text_is(rgb,'NONE',23,21)
root(6);deadline=time.monotonic()+180
while True:
    time.sleep(.5);rgb=capture('polynomial-checks')
    if text_is(rgb,'DONE: photograph all rows',1,24):break
    assert time.monotonic()<deadline
assert text_is(rgb,'ARITHMETIC: PASS',1,6) and read(rgb,30,6,5)==0
assert text_is(rgb,'DENSE PRODUCT 256/256 PASS',1,8)
assert text_is(rgb,'ByteEncode_12 PASS',1,10)
fixture=json.loads((PROJECT/'tests/fixtures/polynomial.json').read_text())
assert read(rgb,16,17,12)==sum(fixture['product'])
timing=dict(schoolbook_x4_vblanks=read(rgb,27,13,9),empty_poll_x4_vblanks=read(rgb,27,14,9),timer_check_vblanks=read(rgb,30,15,6),output_sum=read(rgb,16,17,12),stack_watermark_bytes=read(rgb,7,20,5),free_heap_bytes=read(rgb,26,20,5))
assert timing['schoolbook_x4_vblanks']>0 and timing['timer_check_vblanks']>=2
(a.output/'timing.json').write_text(json.dumps(timing,indent=2)+'\n')
tap('s');tap('s');assert text_is(capture('checks-resume'),'DONE: photograph all rows',1,24)
print('PASS M3 target fixtures, 256-coefficient product, inspector pixels/bytes, coalescing, modular lab and timing',json.dumps(timing),flush=True)

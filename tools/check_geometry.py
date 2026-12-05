"""Verify M2 in the live BlastEm window; reuse M1's X11 path and font decoder.
Run after make host-test with --window ID --output fresh/private/directory.
"""
import runpy,time,json
from pathlib import Path
lib=runpy.run_path(str(Path(__file__).with_name('check_display.py')),run_name='capture_library')
a=lib['a'];tap=lib['tap'];capture=lib['capture'];text_is=lib['text_is'];read_number=lib['read_number'];metrics=lib['metrics'];xd=lib['xd'];PROJECT=lib['PROJECT']
results={}
def match(rgb,fixture):
    expected=(PROJECT/f'build/host/scenes/geometry-{fixture}.pgm').read_bytes().split(b'\n',3)[3]
    for y in range(128):
        for x in range(256):
            off=((y+40)*320+x+32)*3;r,g,b=rgb[off:off+3]
            value=0 if max(r,g,b)<20 else 3 if min(r,g,b)>200 else 1 if b>r and g>r else 2 if r>b else -1
            if value!=expected[y*256+x]:return False
    return True

def settled(fixture,name):
    deadline=time.monotonic()+45
    while time.monotonic()<deadline:
        time.sleep(.3);rgb=capture(name)
        if text_is(rgb,'READY',1,25) and match(rgb,fixture):
            v=metrics(rgb);assert v['queue']==0 and v['dma_failures']==0,v
            v['tail_drain_vblanks']=read_number(rgb,33,22,5)
            results[name]=v;(a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n')
            print('PASS',name,'all 32768 pixels',json.dumps(v),flush=True);return rgb
    raise AssertionError(('Did not settle',name,fixture))

def root_reset():
    tap('Tab');time.sleep(.6)
    assert text_is(capture('root'),'Geometry and Plotter',6,4)
def cube_angle():return read_number(capture('angle'),18,3,3)
xd('windowactivate','--sync',a.window)
root_reset();tap('a');settled(4,'square')
tap('a');tap('Right');tap('Up');tap('a');tap('Right');tap('Up');settled(5,'skewed-lattice')
tap('a');tap('Right');settled(26,'skewed-lattice-zoomed');tap('Left');settled(5,'zoom-restored')
tap('a');tap('Right');settled(6,'equivalent-basis')
tap('Left');settled(5,'basis-restored');tap('d');settled(7,'triangular')
# Inspect a point and zoom while redraws are still pending, then reset a fixture.
tap('Right');tap('Up');rgb=settled(28,'inspected-point')
assert read_number(rgb,3,3,5)==2 and read_number(rgb,12,3,5)==2
tap('a');tap('a');tap('a');tap('Right');tap('s')
root_reset();tap('Down');tap('a');settled(2,'cube6')
# Latest requested pose must win, with immutable uploads and no old trails.
tap('Right');tap('Right');tap('Left');settled(9,'rapid-reverse')
tap('Up');settled(25,'plane-change');tap('Down');settled(9,'plane-restored')
tap('Left');settled(2,'angle-restored')
rec=lib['Recording']();rec.start()
try:
    # Start and stop real animation; recording continues during progressive redraws.
    tap('a');time.sleep(10);tap('a');time.sleep(.4)
    angle=cube_angle();rgb=settled(8+angle//16,'paused-cube')
    time.sleep(2);assert cube_angle()==angle,'Paused angle changed'
finally:rec.stop()
# Leave before pending uploads settle, then resume; latest requested pose wins.
tap('Right');tap('Return');tap('s');angle=cube_angle();settled(8+angle//16,'pending-resume')
tap('d');settled(0,'cubic-grid');tap('d');settled(1,'tesseract');tap('d');settled(2,'cube-again')
# Results panel runs the actual 6D CPU batches; wait without a fixed CPU timeout.
tap('s');tap('Down');tap('Down');tap('a')
deadline=time.monotonic()+180
while True:
    time.sleep(.5);rgb=capture('timing')
    if text_is(rgb,'DONE: photograph all rows',1,24):break
    assert time.monotonic()<deadline,'Benchmark did not finish'
timing={name:read_number(rgb,29,row,8) for name,row in [('projection_256_vblanks',7),('clear_raster_16_vblanks',9),('snapshot_256_vblanks',11),('empty_poll_256_vblanks',13),('empty_poll_16_vblanks',15)]}
timing.update(timer_check_vblanks=read_number(rgb,32,5,5),upload_bytes=read_number(rgb,28,17,8),drain_vblanks=read_number(rgb,28,18,8),total_pose_vblanks=read_number(rgb,28,19,8),stack_watermark_bytes=read_number(rgb,7,20,5),free_heap_bytes=read_number(rgb,26,20,5))
assert timing['timer_check_vblanks']>=2
assert all(timing[k]>0 for k in ['projection_256_vblanks','clear_raster_16_vblanks','snapshot_256_vblanks'])
(a.output/'timing.json').write_text(json.dumps(timing,indent=2)+'\n');print('PASS timing',json.dumps(timing),flush=True)
tap('s');tap('s');rgb=capture('timing-resume')
assert text_is(rgb,'DONE: photograph all rows',1,24)
assert read_number(rgb,29,7,8)==timing['projection_256_vblanks']
tap('Return');settled(2,'timing-return');tap('s');capture('final-menu')
print('PASS M2 geometry, coalescing, pause, reversal, pending navigation and timings',flush=True)

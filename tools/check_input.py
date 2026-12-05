"""Capture actual BlastEm pixels and exercise the three-button mapping on X11.
Requires xdotool, ImageMagick and a focused 640x448 diagnostic window.
Writes raw PPMs and a timestamped input record under --output.
"""
import argparse,ctypes as c,ctypes.util,json,subprocess,time
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--window',required=True);p.add_argument('--output',required=True,type=Path);a=p.parse_args()
a.output.mkdir(parents=True,exist_ok=False)
x=c.CDLL(ctypes.util.find_library('X11'))
class XImage(c.Structure):
    _fields_=[('width',c.c_int),('height',c.c_int),('xoffset',c.c_int),('format',c.c_int),('data',c.c_void_p),('byte_order',c.c_int),('bitmap_unit',c.c_int),('bitmap_bit_order',c.c_int),('bitmap_pad',c.c_int),('depth',c.c_int),('bytes_per_line',c.c_int),('bits_per_pixel',c.c_int),('red_mask',c.c_ulong),('green_mask',c.c_ulong),('blue_mask',c.c_ulong)]
x.XOpenDisplay.argtypes=[c.c_char_p];x.XOpenDisplay.restype=c.c_void_p
x.XGetImage.argtypes=[c.c_void_p,c.c_ulong,c.c_int,c.c_int,c.c_uint,c.c_uint,c.c_ulong,c.c_int];x.XGetImage.restype=c.POINTER(XImage)
x.XDestroyImage.argtypes=[c.POINTER(XImage)]
d=x.XOpenDisplay(None);assert d,'Cannot open X11 display'
def xd(*args):subprocess.run(['xdotool',*args],check=True,stdout=subprocess.DEVNULL)
def capture(n):
    im=x.XGetImage(d,int(a.window),0,0,640,448,0xFFFFFFFF,2);v=im.contents
    assert v.width==640 and v.height==448 and v.bits_per_pixel==32 and v.byte_order==0
    assert (v.red_mask,v.green_mask,v.blue_mask)==(0xff0000,0xff00,0xff)
    stride=v.bytes_per_line;raw=c.string_at(v.data,stride*448);x.XDestroyImage(im)
    # Exact 2x nearest-neighbor window. Select one pixel of each 2x2 block.
    rgb=bytearray(320*224*3)
    for y in range(224):
        row=raw[y*2*stride:y*2*stride+2560]
        rgb[y*960:y*960+960:3]=row[2::8];rgb[y*960+1:y*960+960:3]=row[1::8];rgb[y*960+2:y*960+960:3]=row[0::8]
    path=a.output/f'frame-{n:03}.ppm';path.write_bytes(b'P6\n320 224\n255\n'+rgb)
    return bytes(rgb)
xd('windowactivate','--sync',a.window);xd('key','Tab');time.sleep(1)
# 10 fps, one-second holds, half-second releases. No generated UI pixels.
events=[];frames=[];start=time.monotonic();n=0
schedule=[(None,10)]
for key in ('Up','Down','Left','Right','a','s','d','Return'):schedule.extend([(key,10),(None,5)])
old=None
try:
    for key,count in schedule:
        if old:xd('keyup',old)
        if key:xd('keydown',key)
        events.append({'seconds':round(time.monotonic()-start,3),'key':key or 'release','first_frame':n})
        old=key
        for _ in range(count):
            deadline=start+n/10
            time.sleep(max(0,deadline-time.monotonic()))
            frames.append(capture(n));n+=1
finally:
    if old:xd('keyup',old)
(a.output/'events.json').write_text(json.dumps(events,indent=2)+'\n')
# Readouts must change while held and again on release, for all eight rows.
# Pixel regions correspond to NOW at columns 11..14 and the eight rows 11..18.
checks=[]
def region(frame,row,col,width):
    return b''.join(frame[(y*320+col*8)*3:(y*320+(col+width)*8)*3] for y in range(row*8,(row+1)*8))
for i in range(8):
    held=frames[events[1+2*i]['first_frame']+7];released=frames[events[2+2*i]['first_frame']+3]
    base=region(frames[5],11+i,11,4)
    assert region(held,11+i,11,4)!=base,(i,'no press transition')
    assert region(released,11+i,11,4)==base,(i,'no release transition')
    for col in (17,23):assert region(released,11+i,col,3)!=region(frames[5],11+i,col,3),(i,'missing retained evidence')
    checks.append(dict(control=('Up','Down','Left','Right','A','B','C','Start')[i],press=True,release=True))
(a.output/'checks.json').write_text(json.dumps(checks,indent=2)+'\n')
print('PASS: 8 presses, 8 releases, 16 retained indicators. '+str(n)+' actual frames at 10 fps.')

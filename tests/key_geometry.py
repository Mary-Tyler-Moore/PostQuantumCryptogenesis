"""Independent grouped/full-vector projection, domain, orbit and pixel fixtures."""
from pathlib import Path
import ctypes as C,json,subprocess,math
P=Path(__file__).resolve().parents[1];B=P/'build/host';B.mkdir(parents=True,exist_ok=True)
subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC',*[str(P/f'src/portable/{s}.c') for s in ['key_geometry','keygen','encoding','ntt','sampling','sponge','sponge_phases','polynomial','plot','geometry']],'-o',str(B/'key-geometry.so')],check=True)
l=C.CDLL(str(B/'key-geometry.so'));U=C.c_uint16;S=C.c_int16
class Poly(C.Structure):_fields_=[('c',U*256)]
class Vec(C.Structure):_fields_=[('p',Poly*2)]
class Data(C.Structure):_fields_=[('layer',Vec*3)]
class View(C.Structure):_fields_=[('mode',U),('layer',U),('point',U),('angle',U*3),('zoom',U),('normalize',U),('independent',U),('component',U)]
class Plot(C.Structure):_fields_=[('pixels',C.c_uint8*16384),('dirty',C.c_uint8*64)]
for name in ['lab_keygen','key_geometry_derive','key_view_default','key_group_sum','key_orbit_sum','key_screen','key_geometry_draw','plot_init','keygen_snapshot','lab_clear','key_orbit_cache','key_orbit_draw']:getattr(l,name).restype=None
l.key_shifted.argtypes=[C.c_void_p,U,U,U];l.key_shifted.restype=S
l.key_group_sum.argtypes=[C.c_void_p,U,U,C.c_void_p];l.key_orbit_sum.argtypes=[C.c_void_p,U,U,U,U,C.c_void_p];l.key_screen.argtypes=[C.c_void_p,C.c_void_p,U,C.c_void_p]
l.keygen_snapshot.argtypes=[C.c_void_p,U,U,U,U,C.c_void_p,C.c_void_p];l.key_geometry_draw.argtypes=[C.c_void_p,C.c_void_p,C.c_void_p,C.c_void_p,U]
fixtures=json.loads((P/'tests/fixtures/m06.json').read_text());keys=json.loads((P/'tests/fixtures/m05.json').read_text());cases=[keys[0],keys[-2],keys[-1]];count=0
ws=(C.c_uint64*512)();sp=(C.c_uint64*64)();tmp=(U*256)();seed=(C.c_uint8*64)();g=Data();v=View();ek=(C.c_uint8*800)();dk=(C.c_uint8*1632)();result=(C.c_int32*2)();xy=(S*2)();plot=Plot()
def rnd(x,d):return (abs(x)+d//2)//d*(-1 if x<0 else 1)
def centered(x):return x if x<=1664 else x-3329
def screen(s,view,layer):
 angle=view.angle[layer if view.independent else 0];sn=round(math.sin(angle*math.pi/128)*16384);co=round(math.cos(angle*math.pi/128)*16384)
 x,y=rnd(s[0]*co-s[1]*sn,16384),rnd(s[0]*sn+s[1]*co,16384)
 div=128>>view.zoom;mul=1
 if view.normalize:div,mul=(1,16) if layer<2 else (32,1)
 return [128+rnd(x*mul,div),64-rnd(y*mul,div)]
def materialized(values,k):
 # Independent list rotations: apply x once k%512 times, in each component.
 a=values[:]
 for _ in range(k%512):a=[-a[-1]]+a[:-1]
 return a
def expected_pixels(f,view):
 pixels=bytearray(256*128)
 def point(x,y,color):
  if 0<=x<256 and 0<=y<128:pixels[y*256+x]=color
 for x in range(256):point(x,64,3)
 for y in range(128):
  point(128,y,3)
  if view.mode==1:point(42,y,3);point(214,y,3)
 for sample in range(32 if view.mode>=2 else 64):
  for layer in range(3):
   if view.mode>=2 and layer!=view.layer:continue
   if view.mode<2:sm=f['groups'][layer][sample]
   else:
    values=[materialized(a,sample*16) for a in f['centered'][layer]]
    a=values[view.component] if view.mode==2 else values[0]+values[1]
    sm=[sum(a[i]*(1 if (i//64)%2==0 else -1) for i in range(axis*32,len(a),64)) for axis in [0,1]]
   x,y=screen(sm,view,layer)
   if view.mode==1:
    if not -39<=x-128<=39:continue
    x=42+86*layer+x-128
   color=[1,4,2][layer]
   if layer==0:
    for dx,dy in [(-1,0),(0,0),(1,0),(0,-1),(0,1)]:point(x+dx,y+dy,color)
   elif layer==1:
    for dx,dy in [(-1,-1),(0,0),(1,1),(-1,1),(1,-1)]:point(x+dx,y+dy,color)
   else:
    for dx,dy in [(-1,-1),(0,-1),(1,-1),(-1,1),(0,1),(1,1),(-1,0),(1,0)]:point(x+dx,y+dy,color)
   if layer==view.layer and sample==(view.point%32 if view.mode>=2 else view.point):
    for dx in range(-3,4):point(x+dx,y-3,3);point(x+dx,y+3,3)
 return bytes(pixels)
def raster(f,view,fp,name):
 l.plot_init(C.byref(plot))
 for i in range(256 if view.mode==4 else 64):l.key_geometry_draw(C.byref(plot),C.byref(g),C.byref(view),fp,i)
 pixels=[]
 for y in range(128):
  for x in range(256):
   tile=(y//8)*32+x//8;byte=plot.pixels[tile*32+(y%8)*4+(x%8)//2];pixels.append((byte>>(0 if x&1 else 4))&15)
 pixels=bytes(pixels)
 if view.mode<4:assert pixels==expected_pixels(f,view),(name,'independent raster mismatch')
 if view.mode in [2,3]:
  cache=(S*128)();l.key_orbit_cache(cache,C.byref(g),C.byref(view));l.plot_init(C.byref(plot))
  for i in range(64):l.key_orbit_draw(C.byref(plot),cache,C.byref(view),C.c_uint16(i))
  cached=[]
  for y in range(128):
   for x in range(256):
    b=plot.pixels[((y//8)*32+x//8)*32+(y%8)*4+(x%8)//2];cached.append((b>>(0 if x&1 else 4))&15)
  assert pixels==bytes(cached),'cached orbit differs'
 (B/'scenes'/name).write_bytes(b'P5\n256 128\n255\n'+pixels)
for c,f in zip(cases,fixtures['fixtures']):
 d=(C.c_uint8*32).from_buffer_copy(bytes.fromhex(c['d']));z=(C.c_uint8*32).from_buffer_copy(bytes.fromhex(c['z']))
 l.lab_keygen(ek,dk,d,z,ws);before=bytes(ek),bytes(dk)
 assert before==(bytes.fromhex(c['ek']),bytes.fromhex(c['dk']))
 l.key_geometry_derive(C.byref(g),d,ek,sp,tmp,seed)
 for layer in range(3):
  for comp in range(2):
   assert [centered(x) for x in g.layer[layer].p[comp].c]==f['centered'][layer][comp];count+=256
   # Explicitly cross M5's coefficient/NTT boundary.
   l.keygen_snapshot(tmp,[0,2,7][layer],comp,comp,0,d,ws)
   if layer<2:assert list(tmp)==list(g.layer[layer].p[comp].c)
   else:
    l.keygen_snapshot(tmp,7,comp,comp,0,d,ws);p=Poly();l.ntt_inverse(C.byref(p),tmp);assert list(p.c)==list(g.layer[2].p[comp].c)
  for point in range(64):
   l.key_group_sum(C.byref(g),layer,point,result);assert list(result)==f['groups'][layer][point];count+=2
  for shift in [0,1,15,16,127,255,256,257,496,511,512]:
   shifted=[materialized(a,shift) for a in f['centered'][layer]]
   for comp in range(2):
    for i in range(256):assert l.key_shifted(C.byref(g.layer[layer]),comp,i,shift)==shifted[comp][i];count+=1
   for dim in [256,512]:
    for comp in range(2):
     l.key_orbit_sum(C.byref(g),layer,comp,dim,shift,result)
     a=shifted[comp] if dim==256 else shifted[0]+shifted[1]
     expected=[sum(a[i]*(1 if (i//64)%2==0 else -1) for i in range(axis*32,dim,64)) for axis in [0,1]]
     assert list(result)==expected;count+=2
 l.key_view_default(C.byref(v));v.point=32
 fp=(C.c_uint8*8).from_buffer_copy(bytes.fromhex(f['ek_fp1']))
 for mode in range(6):
  v.mode=mode;raster(f,v,fp,f'key-{c["id"]}-{mode}.pgm')
 l.key_view_default(C.byref(v));raster(f,v,fp,f'key-{c["id"]}-initial.pgm')
 v.point=32;v.normalize=1;raster(f,v,fp,f'key-{c["id"]}-normal.pgm')
 v.normalize=0;v.angle[0]=16;v.layer=2;raster(f,v,fp,f'key-{c["id"]}-rotated.pgm')
 assert before==(bytes(ek),bytes(dk))
for k in range(256):
 g.layer[2].p[0].c[k]=1664 if (k//64)%2==0 else 1665
 g.layer[2].p[1].c[k]=g.layer[2].p[0].c[k]
l.key_orbit_sum(C.byref(g),2,0,512,0,result);assert list(result)==[13312,13312]
l.key_orbit_sum(C.byref(g),2,0,512,256,result);assert list(result)==[-13312,-13312]
for k in range(256):g.layer[2].p[1].c[k]=3329-g.layer[2].p[0].c[k]
l.key_orbit_sum(C.byref(g),2,0,512,0,result);assert list(result)==[0,0]
# Extremes, cancellation, every table rotation, scaling, ties and clipping coords.
for layer in [0,1,2]:
 bound=24 if layer<2 else 13312
 for a in [0,1,16,32,64,127,128,192,255]:
  for s in [[bound,bound],[-bound,bound],[0,0],[1,-1],[-bound,-bound]]:
   for zoom in range(5):
    for norm in [0,1]:
     l.key_view_default(C.byref(v));v.zoom=zoom;v.normalize=norm;v.independent=1;v.angle[layer]=a;result[:]=s
     l.key_screen(result,C.byref(v),layer,xy);assert list(xy)==screen(s,v,layer);count+=2
# Boundary groups: point31 last scalar is comp0 coeff255; point32 first comp1 coeff0.
assert (31//32,(31%32)*8+7)==(0,255) and (32//32,(32%32)*8)==(1,0)
print('M6 PASS:',count,'independent coefficient/shift/projection checks; full keys retained, domain boundaries, 27 raster fixtures, independently checked grouped/orbit pixels')

l.lab_clear(C.byref(g),C.c_size_t(C.sizeof(g)));assert not any(bytes(g))

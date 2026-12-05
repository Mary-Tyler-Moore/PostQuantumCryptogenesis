"""Independent finite root/orbit, exact strip and toy-lab verification."""
from pathlib import Path
import ctypes as C,json,subprocess,math,itertools
P=Path(__file__).resolve().parents[1];B=P/'build/host';B.mkdir(parents=True,exist_ok=True)
subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC',*[str(P/f'src/portable/{s}.c') for s in ['coxeter','geometry','polynomial','encoding']],'-o',str(B/'coxeter.so')],check=True)
l=C.CDLL(str(B/'coxeter.so'));I=C.c_int16;U=C.c_uint16
l.cox_vertex.argtypes=[U,U,C.c_void_p];l.cox_action.argtypes=[U,U,C.c_void_p,C.c_void_p];l.cox_project.argtypes=[U,C.c_void_p,U,C.c_void_p];l.cox_window.argtypes=[C.c_void_p];l.cox_window.restype=U;l.cox_candidate.argtypes=[U,C.c_void_p];l.toy_nearest.argtypes=[I,I,U,C.c_void_p];l.toy_nearest.restype=U
j=json.loads((P/'tests/fixtures/m08.json').read_text());v=(I*8)();w=(I*8)();xy=(I*2)();count=0
rnd=lambda a,d:(abs(a)+d//2)//d*(-1 if a<0 else 1)
def projected(f,values,scale):return [128+rnd(sum(a*b for a,b in zip(values,f['quantized'][0]))*scale,16384*f['root_coordinate_divisor']),64-rnd(sum(a*b for a,b in zip(values,f['quantized'][1]))*scale,16384*f['root_coordinate_divisor'])]
for o,f in enumerate([j['families'][0],j['families'][0],j['families'][1],j['families'][2],j['families'][3]]):
 vertices=j['cube']['vertices'] if o==0 else f['roots'];assert l.cox_count(o)==len(vertices)
 for index,values in enumerate(vertices):
  l.cox_vertex(o,index,v);assert list(v)[:f['dim']]==values,(o,index,list(v),values);count+=1
  for step in range(f['h']):
   l.cox_action(o,step,v,w);mat=f['actions'][step];want=[round(sum(a*b for a,b in zip(row,values))/f['action_scale']) for row in mat];assert list(w)[:f['dim']]==want;count+=1
   for scale in [8,24,32,48,52]:
    l.cox_project(o,w,scale,xy);assert list(xy)==projected(f,want,scale)
    # Independent wide ambient/weight projection, pixel tolerance declared first.
    real=[sum(a*b for a,b in zip(row,want))/f['root_coordinate_divisor'] for row in f['weights']]
    assert abs(xy[0]-(128+real[0]*scale))<=1 and abs(xy[1]-(64-real[1]*scale))<=1;count+=2
accepted=[]
for index,q in enumerate(itertools.product([-1,0,1],repeat=6)):
 l.cox_candidate(index,v);assert list(v)[:6]==[2*a for a in q]
 yes=l.cox_window(v);assert bool(yes)==(list(q) in j['strip']['accepted']);count+=1
 if yes:accepted.append(list(q))
assert accepted==j['strip']['accepted'] and len(accepted)==61
for ex in j['strip']['examples']:
 v[:]=ex['q2']+[0,0];assert l.cox_window(v)==ex['expected'];count+=1
class Toy(C.Structure):_fields_=[('a',U),('s',U),('q',U),('e',I)]
l.toy_b.argtypes=[C.c_void_p,U,U];l.toy_b.restype=U;l.toy_candidates.argtypes=[C.c_void_p];l.toy_candidates.restype=C.c_uint32
for q in range(5,24):
 for a,s,e in [(5%q,3,1),(q-1,q-1,-3),(0,0,0),(2,1,3)]:
  t=Toy(a,s,q,e);mask=0
  for sample in range(2):assert l.toy_b(C.byref(t),sample,1)==(((a+sample)%q)*s+e)%q
  for secret in range(q):
   fit=True
   for sample in range(2):
    r=((((a+sample)%q)*s+e)-((a+sample)%q)*secret)%q;r=r-q if r>q//2 else r
    if abs(r)>abs(e):fit=False
   if fit:mask|=1<<secret
  assert l.toy_candidates(C.byref(t))==mask;count+=1
# Nearest lattice points: cross-check small search with wider independent scan.
for eq in [0,1]:
 for x,y in itertools.product(range(-32,33,4),repeat=2):
  out=(I*4)();d=l.toy_nearest(x,y,eq,out)
  expected=min(((x-(20*i+(6+20*eq)*k))**2+(y-18*k)**2,i,k,20*i+(6+20*eq)*k,18*k) for i in range(-8,9) for k in range(-8,9))
  assert (d,*out)==expected;count+=1
out=(I*4)();assert l.toy_nearest(27,14,0,out)==17 and list(out)==[1,1,26,18]
assert l.toy_nearest(27,14,1,out)==17 and list(out)==[0,1,26,18]
# Independent screen pixels: Bresenham and point marks in a symmetric crop.
def raster(points,edges,selected=None):
 p=bytearray(256*128)
 def point(x,y,c):
  if 0<=x<256 and 0<=y<128:p[y*256+x]=c
 def line(a,b,c):
  x,y=a;xx,yy=b;dx=abs(xx-x);sx=1 if x<xx else -1;dy=-abs(yy-y);sy=1 if y<yy else -1;error=dx+dy
  while True:
   point(x,y,c)
   if x==xx and y==yy:break
   e=2*error
   if e>=dy:error+=dy;x+=sx
   if e<=dx:error+=dx;y+=sy
 for a,b in edges:line(points[a],points[b],1)
 for x,y in points:point(x,y,2)
 if selected is not None:
  x,y=selected
  for dx,dy in [(-2,0),(-1,0),(0,0),(1,0),(2,0),(0,-2),(0,-1),(0,1),(0,2)]:point(x+dx,y+dy,3)
 return bytes(p)
for o,f in enumerate([j['families'][0],j['families'][0],j['families'][1],j['families'][2],j['families'][3]]):
 for step in [0,1]:
  vertices=j['cube']['vertices'] if o==0 else f['roots'];points=[];scale=48 if o==0 else 32
  for values in vertices:
   mat=f['actions'][step];transformed=[round(sum(a*b for a,b in zip(row,values))/f['action_scale']) for row in mat];points.append(projected(f,transformed,scale))
  edges=j['cube']['edges'] if o==0 else []
  (B/'scenes'/f'cox-{o}-{step}.pgm').write_bytes(b'P5\n256 128\n255\n'+raster(points,edges,points[0]))
f=j['families'][0];points=[projected(f,[2*a for a in q],24) for q in accepted]
for edges,name in [(j['strip']['edges'],'edges'),([],'points')]:
 (B/'scenes'/f'cox-strip-{name}.pgm').write_bytes(b'P5\n256 128\n255\n'+raster(points,edges))
print('M8 PASS:',count,'independent root/action/project/window/toy checks;12 independent pixel fixtures; declared1-pixel tolerance, exact membership')

"""Original reproducible Coxeter bases, exact strip facets and finite fixtures.
Pure Python standard library. No private PDF/reference is a build dependency.
"""
from pathlib import Path
import math,itertools,json,hashlib,collections
P=Path(__file__).resolve().parents[2]
def eye(n):return [[float(i==j) for j in range(n)] for i in range(n)]
def mul(a,b):return [[sum(x*y for x,y in zip(row,col)) for col in zip(*b)] for row in a]
def mv(a,v):return [sum(x*y for x,y in zip(row,v)) for row in a]
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def transpose(a):return list(map(list,zip(*a)))
def reflect(a):
 n=len(a);norm=dot(a,a);return [[float(i==j)-2*a[i]*a[j]/norm for j in range(n)] for i in range(n)]
def cox(simple):
 c=eye(len(simple[0]))
 for a in simple:c=mul(c,reflect(a))
 return c
# Plane spectral projector P=(2/h)sum cos(2pi k/h) C^k, then orientation.
def basis(c,h):
 n=len(c);powers=[eye(n)]
 for _ in range(h):powers.append(mul(powers[-1],c))
 assert max(abs(powers[h][i][j]-(i==j)) for i in range(n) for j in range(n))<1e-10
 assert all(max(abs(powers[k][i][j]-(i==j)) for i in range(n) for j in range(n))>1e-8 for k in range(1,h))
 proj=[[sum(2/h*math.cos(2*math.pi*k/h)*powers[k][i][j] for k in range(h)) for j in range(n)] for i in range(n)]
 x=[row[0] for row in proj]
 length=math.sqrt(dot(x,x));x=[a/length for a in x]
 if x[0]<0:x=[-a for a in x]
 theta=2*math.pi/h;y=[(a-math.cos(theta)*b)/math.sin(theta) for a,b in zip(mv(c,x),x)]
 assert abs(dot(x,x)-1)<1e-10 and abs(dot(y,y)-1)<1e-10 and abs(dot(x,y))<1e-10
 assert max(abs(a-b) for a,b in zip(mv(c,y),[-math.sin(theta)*a+math.cos(theta)*b for a,b in zip(x,y)]))<1e-10
 return [x,y],powers[:-1]
def coordinate_roots(n,kind):
 roots=[]
 if kind=='B':
  for i in range(n):
   for sign in [-1,1]:v=[0]*n;v[i]=2*sign;roots.append(v)
 if kind=='F':
  for i in range(n):
   for sign in [-1,1]:v=[0]*n;v[i]=2*sign;roots.append(v)
  roots+=list(map(list,itertools.product([-1,1],repeat=4)))
 for i,j in itertools.combinations(range(n),2):
  for a,b in itertools.product([-2,2],repeat=2):v=[0]*n;v[i]=a;v[j]=b;roots.append(v)
 if kind=='E8':roots+=[list(v) for v in itertools.product([-1,1],repeat=8) if sum(a<0 for a in v)%2==0]
 return roots
# B6 simple roots and cube Voronoi vertices, doubled Cartesian coordinates.
simple_b=[[int(j==i)-int(j==i+1) for j in range(6)] for i in range(5)]+[[0,0,0,0,0,1]]
# E6 simple-coordinate Gram matrix: arms2,2,1; determinant3.
g=[[2*int(i==j) for j in range(6)] for i in range(6)]
for i,j in [(0,1),(1,2),(2,3),(3,4),(2,5)]:g[i][j]=g[j][i]=-1
L=[[0.]*6 for _ in range(6)]
for i in range(6):
 for j in range(i+1):L[i][j]=math.sqrt(g[i][i]-sum(L[i][k]**2 for k in range(j))) if i==j else (g[i][j]-sum(L[i][k]*L[j][k] for k in range(j)))/L[j][j]
def er(v,i):
 out=list(v);out[i]-=sum(g[i][j]*v[j] for j in range(6));return tuple(out)
roots_e={(1,0,0,0,0,0)};todo=list(roots_e)
while todo:
 v=todo.pop()
 for i in range(6):
  w=er(v,i)
  if w not in roots_e:roots_e.add(w);todo.append(w)
# Independent bounded norm enumeration, no reflection traversal.
independent={v for v in itertools.product(range(-3,4),repeat=6) if sum(2*a*a for a in v)-2*sum(v[i]*v[j] for i,j in [(0,1),(1,2),(2,3),(3,4),(2,5)])==2}
assert roots_e==independent and len(roots_e)==72
positive=sorted(v for v in roots_e if all(a>=0 for a in v));assert len(positive)==36
roots_e=positive+[tuple(-a for a in v) for v in positive]
# Integer E6 simple-coordinate reflection matrices, matching ambient action.
ce=eye(6)
for i in range(6):
 r=eye(6)
 for j in range(6):r[i][j]-=g[i][j]
 ce=mul(ce,r)
epowers=[eye(6)]
for _ in range(11):epowers.append(mul(epowers[-1],ce))
simple_f=[[0,1,-1,0],[0,0,1,-1],[0,0,0,1],[.5,-.5,-.5,-.5]]
simple_e8=[[.5,-.5,-.5,-.5,-.5,-.5,-.5,.5],[1,1,0,0,0,0,0,0],[-1,1,0,0,0,0,0,0]]
for i in range(1,6):v=[0]*8;v[i]=-1;v[i+1]=1;simple_e8.append(v)
objects=[];families=[]
for name,simple,h,roots,divisor in [('B6',simple_b,12,coordinate_roots(6,'B'),2),('E6',L,12,list(map(list,roots_e)),1),('F4',simple_f,12,coordinate_roots(4,'F'),2),('E8',simple_e8,30,coordinate_roots(8,'E8'),2)]:
 c=cox(simple);axes,powers=basis(c,h)
 weights=[[dot(axis,a) for a in L] for axis in axes] if name=='E6' else axes
 cp=epowers if name=='E6' else powers;mult=1 if name in ['B6','E6'] else 4
 mats=[[[round(v*mult) for v in row] for row in mat] for mat in cp]
 assert all(abs(mat[i][j]*mult-mats[k][i][j])<1e-9 for k,mat in enumerate(cp) for i in range(len(mat)) for j in range(len(mat))),name
 real_roots=[mv(transpose(L),v) for v in roots] if name=='E6' else [[a/2 for a in v] for v in roots]
 rootset={tuple(v) for v in roots}
 for k in range(h):
  transformed=[]
  for v in roots:
   out=[round(a/mult) for a in mv(mats[k],v)];assert tuple(out) in rootset;transformed.append(out)
  assert len({tuple(v) for v in transformed})==len(roots)
 coords=[[dot(w,v)/divisor for w in weights] for v in roots]
 quant=[[round(a*16384) for a in w] for w in weights]
 error=max(abs(sum(v[j]*(weights[a][j]-quant[a][j]/16384) for j in range(len(v)))/divisor) for v in roots for a in range(2))
 assert error<.001
 families.append(dict(name=name,h=h,dim=len(simple),simple=simple,ambient_coxeter=c,axes=axes,weights=weights,quantized=quant,action_scale=mult,actions=mats,root_coordinate_divisor=divisor,roots=roots,projected=coords,root_count=len(roots),norms=sorted(set(round(dot(v,v),8) for v in real_roots)),world_quantization_error_max=error,pixel_tolerance=1))
assert [f['root_count'] for f in families]==[72,72,48,240]
# B6 analytic eigenvector reference, independent of the spectral projector.
b=families[0];assert max(abs(b['axes'][a][i]-(math.cos(i*math.pi/6) if a==0 else math.sin(i*math.pi/6))/math.sqrt(3)) for a in range(2) for i in range(6))<1e-10
cube=[[1 if (i>>j)&1 else -1 for j in range(6)] for i in range(64)];edges=[(i,i^(1<<j)) for i in range(64) for j in range(6) if not(i>>j)&1];assert len(edges)==192 and len(set(edges))==192
# Exact Q(sqrt3) algebra for the20 facet pairs of the projected6-cube.
def add(a,b):return (a[0]+b[0],a[1]+b[1])
def neg(a):return (-a[0],-a[1])
def sub(a,b):return add(a,neg(b))
def times(a,b):return (a[0]*b[0]+3*a[1]*b[1],a[0]*b[1]+a[1]*b[0])
def sign(a):
 x,y=a
 if not x:return (y>0)-(y<0)
 if not y or x*y>0:return (x>0)-(x<0)
 return ((x>0)-(x<0)) if x*x>3*y*y else ((y>0)-(y<0))
xx=[(2,0),(0,1),(1,0),(0,0),(-1,0),(0,-1)];yy=[(0,0),(1,0),(0,1),(2,0),(0,1),(1,0)]
facets=[]
for a,b,c in itertools.combinations(range(6),3):
 n=[(0,0)]*6;n[a]=sub(times(xx[b],yy[c]),times(xx[c],yy[b]));n[b]=sub(times(xx[c],yy[a]),times(xx[a],yy[c]));n[c]=sub(times(xx[a],yy[b]),times(xx[b],yy[a]));support=(0,0)
 for x in n:support=add(support,x if sign(x)>=0 else neg(x))
 facets.append(dict(normal=n,support=support))
def member(q2):
 boundary=False
 for f in facets:
  dotq=(sum(n[0]*q for n,q in zip(f['normal'],q2)),sum(n[1]*q for n,q in zip(f['normal'],q2)))
  for v in [sub(f['support'],dotq),add(f['support'],dotq)]:
   s=sign(v)
   if s<0:return 0
   if not s:boundary=True
 return 2 if boundary else 1
accepted=[];rejected=[]
for q in itertools.product([-1,0,1],repeat=6):
 q2=[2*a for a in q];m=member(q2)
 # Independent floating facet cross products, check whole finite search.
 float_member=True
 for a,b,c in itertools.combinations(range(6),3):
  x,y=families[0]['axes'];n=[0.]*6;n[a]=x[b]*y[c]-x[c]*y[b];n[b]=x[c]*y[a]-x[a]*y[c];n[c]=x[a]*y[b]-x[b]*y[a]
  if abs(dot(n,q2))>sum(abs(v) for v in n)+1e-10:float_member=False;break
 assert bool(m)==float_member
 (accepted if m else rejected).append(list(q))
assert len(accepted)==61 and len(rejected)==668
projected=[[dot(w,q) for w in families[0]['axes']] for q in accepted];assert len(set((round(x,9),round(y,9)) for x,y in projected))==61
strip_edges=[(i,j) for i in range(61) for j in range(i+1,61) if sum(abs(a-b) for a,b in zip(accepted[i],accepted[j]))==1];assert len(strip_edges)==108
for mat in families[0]['actions']:assert {tuple(round(x) for x in mv(mat,q)) for q in accepted}==set(map(tuple,accepted))
examples=[dict(name='origin',q2=[0]*6,expected=1),dict(name='unit-axis',q2=[2,0,0,0,0,0],expected=1),dict(name='rejected-kernel',q2=[2,0,-2,0,2,0],expected=0),dict(name='closed-window-facet',q2=[1,-1,1,0,0,0],expected=2)]
for ex in examples:assert member(ex['q2'])==ex['expected']
fixture=dict(version='COXETER-1',paper=dict(title='12-fold Symmetric Quasicrystallography from affine E6, B6, and F4',authors=['Mehmet Koca','Nazife O. Koca','Ramazan Koc'],local_pdf_sha256='9818ac9067cff554da966353493b54e68e2c4f2c8543ea8e5b702cb89652176d',url='https://arxiv.org/abs/1306.3316',figures={'B6cube':'local p13 Fig6','B6strip':'local p15 Fig7','E6roots':'local p10 Fig2(d)','E6weight_lattice':'local p11 Fig3, not shipped','F4':'local pp16-18, finite root extension; full strip not shipped'}),tolerances=dict(orthonormal=1e-10,eigenvector=1e-10,projection_world=.001,pixels=1,symmetry_crop='whole bounded orbit, symmetric centered viewport'),families=families,cube=dict(vertices=cube,edges=edges,norm_squared=1.5),strip=dict(lattice='Z6 generated by B6 short roots; not E6 weights',parallel='B6-CP12-1',perpendicular='orthogonal complement of parallel2-plane',window='P_perp([-1/2,1/2]^6), exact20 support-facet pairs',boundary='closed, exact Q(sqrt3) comparison',search=[-1,1],candidates=729,point_cap=64,accepted=accepted,rejected_count=668,edges=strip_edges,edge_rule='original Z6 points differ by one signed coordinate unit',projected=projected,examples=examples,facets=facets,multiplicity=1,deduplication_tolerance=1e-9,distinct_projected_count=61),open=['E6 weight-lattice Fig3 strip/window720 vertices','F4 full lattice window/strip'],shipped=['B6 cube64/192','B6 exact61-point strip108 edges','B6 roots72','E6 roots72','F4 roots48','E8 roots240 on its separate30-fold plane','toy scalar LWE','bounded nearest lattice point'])
for family in families:
 multiplicities=collections.Counter((round(x,9),round(y,9)) for x,y in family['projected'])
 family['distinct_projected_points']=len(multiplicities);family['projection_multiplicity_histogram']=dict(collections.Counter(multiplicities.values()))
xy_cube=[tuple(round(dot(w,v)/2,9) for w in families[0]['weights']) for v in cube];mult_cube=collections.Counter(xy_cube)
fixture['cube']['distinct_projected_points']=len(mult_cube);fixture['cube']['projection_multiplicity_histogram']=dict(collections.Counter(mult_cube.values()))
(P/'tests/fixtures/m08.json').write_text(json.dumps(fixture,indent=2)+'\n')
def arr(v):return '{'+','.join(arr(x) if isinstance(x,(list,tuple)) else str(x) for x in v)+'}'
s='#ifndef CRYPTOGENESIS_COXETER_TABLES_H\n#define CRYPTOGENESIS_COXETER_TABLES_H\n#include <stdint.h>\n/* Original mathematical construction; tests/fixtures/generate_coxeter.py.\n * Literature and provenance in tests/fixtures/m08.json. No paper images/code copied. */\n'
for family in families:
 name=family['name'].lower();d=family['dim'];s+=f'static const int16_t {name}_axes[2][{d}]='+arr(family['quantized'])+';\n';s+=f'static const int8_t {name}_actions[{family["h"]}][{d}][{d}]='+arr(family['actions'])+';\n'
s+='static const int8_t e6_positive[36][6]='+arr(positive)+';\n'
s+='static const int8_t b6_facets[20][7][2]='+arr([f['normal']+[f['support']] for f in facets])+';\n#endif\n';(P/'src/portable/coxeter_tables.h').write_text(s)
print('PASS B6 cube64/192; strip61/729,108 edges, exact facets/boundaries; E6/F4/E8 roots72/48/240, orders12/12/30; orthonormal eigenplanes and symmetry')
if __name__=='__main__':pass

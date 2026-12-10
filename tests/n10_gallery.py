"""Gallery geometry against independent M8 fixtures and polygon definitions."""
import ctypes as C,json,math,struct,subprocess,tempfile,unittest,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class Gallery(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.tmp=tempfile.TemporaryDirectory();p=Path(cls.tmp.name)
  (p/'helper.c').write_text('#include "n10_gallery.h"\n#include <stddef.h>\nsize_t size(void){return sizeof(N10Gallery);}\nvoid copy(N10Gallery *s,uint8_t *out){unsigned i;for(i=0;i<s->length;i++)out[i]=s->wire[i];}\n')
  subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC','-I'+str(ROOT/'src/portable'),*[str(ROOT/'src/portable'/(x+'.c')) for x in ['n10_gallery','coxeter','geometry','polynomial','encoding']],str(p/'helper.c'),'-o',str(p/'gallery.so')],check=True)
  cls.lib=C.CDLL(str(p/'gallery.so'));cls.lib.size.restype=C.c_size_t
  cls.lib.n10_gallery_init.argtypes=[C.c_void_p];cls.lib.n10_gallery_prepare.argtypes=[C.c_void_p,C.c_uint8,C.c_uint8,C.c_uint32];cls.lib.copy.argtypes=[C.c_void_p,C.c_void_p];cls.lib.n10_gallery_orbit.argtypes=[C.c_void_p,C.c_uint8,C.c_uint32,C.c_void_p]
  cls.fixture=json.loads((ROOT/'tests/fixtures/m08.json').read_text())
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def setUp(self):self.state=C.create_string_buffer(self.lib.size());self.lib.n10_gallery_init(self.state)
 def load(self,scene,sides=0):
  self.lib.n10_gallery_prepare(self.state,scene,sides,123);out=C.create_string_buffer(656);self.lib.copy(self.state,out);raw=out.raw
  version,kind,step,selected,n,e,vb,generation=struct.unpack('>4BHHII',raw[:16]);self.assertEqual((version,kind,vb),(1,scene,123))
  points=[struct.unpack_from('>hh',raw,16+4*i) for i in range(n)];edges=[tuple(raw[16+4*n+2*i:18+4*n+2*i]) for i in range(e)]
  return points,edges,(step,selected),raw
 def project(self,v,scale):
  axes=self.fixture['families'][0]['quantized'];rnd=lambda n:(abs(n)+16384)//32768*(-1 if n<0 else 1)
  return (128+rnd(sum(a*b for a,b in zip(v,axes[0]))*scale),64-rnd(sum(a*b for a,b in zip(v,axes[1]))*scale))
 def test_cube_fixed_background_and_exact_12_step_highlight(self):
  points,edges,meta,raw=self.load(1);cube=self.fixture['cube'];self.assertEqual(points,[self.project(v,48) for v in cube['vertices']]);self.assertEqual(edges,[tuple(x) for x in cube['edges']]);self.assertEqual(meta,(0,0))
  self.assertEqual(len(points),64);self.assertEqual(len(edges),192)
  original=set(points);edge_set={tuple(sorted(e)) for e in edges}
  for step in range(1,13):
   out=C.create_string_buffer(16);self.lib.n10_gallery_orbit(self.state,1,124,out);h=struct.unpack('>4BHHII',out.raw);expected=step%12
   matrix=self.fixture['families'][0]['actions'][expected];mapping=[]
   for v in cube['vertices']:
    r=[sum(a*b for a,b in zip(row,v)) for row in matrix];mapping.append(sum((1<<i) for i,c in enumerate(r) if c>0))
   self.assertEqual(h[2],expected);self.assertEqual(h[3],mapping[0]);self.assertEqual(set(points[i] for i in mapping),original)
   self.assertEqual({tuple(sorted((mapping[a],mapping[b]))) for a,b in edges},edge_set)
  self.assertEqual(h[3],0)
  self.lib.n10_gallery_orbit(self.state,2,125,out);self.assertEqual(out.raw[2],11)
 def test_patch_points_and_adjacency_match_M8(self):
  points,edges,meta,raw=self.load(2);fixture=self.fixture['strip'];self.assertEqual(len(points),61);self.assertEqual(len(edges),108)
  self.assertEqual(points,[self.project([2*x for x in v],24) for v in fixture['accepted']]);self.assertEqual(edges,[tuple(x) for x in fixture['edges']]);self.assertEqual(raw[476:480],bytes(4))
 def test_polygons_3_through_16_constant_center_radius_and_closure(self):
  for n in range(3,17):
   points,edges,meta,raw=self.load(3,n);self.assertEqual(len(points),n);self.assertEqual(meta,(n,255));self.assertEqual(edges,[(i,(i+1)%n) for i in range(n)])
   for i,(x,y) in enumerate(points):
    self.assertLessEqual(abs(x-(128+40*math.sin(2*math.pi*i/n))),1.1);self.assertLessEqual(abs(y-(64-40*math.cos(2*math.pi*i/n))),1.1)
    self.assertLessEqual(abs(math.hypot(x-128,y-64)-40),.8)
class Decoder(unittest.TestCase):
 def test_invalid_counts_and_indices_fail_closed(self):
  sys.path.insert(0,str(ROOT/'host'))
  from n10_server import gallery_pose
  for scene,raw in [(1,bytes(656)),(2,bytes(480)),(3,bytes(112))]:
   with self.assertRaises(ValueError):gallery_pose(raw,scene,True)
  raw=bytearray(112);struct.pack_into('>4BHHII',raw,0,1,3,3,255,3,3,1,1)
  raw[28:34]=bytes([0,1,1,2,2,0]);gallery_pose(raw,3,True)
  raw[28]=3
  with self.assertRaises(ValueError):gallery_pose(raw,3,True)
if __name__=='__main__':unittest.main()

"""Exact baseline, window nesting, stable IDs, seed orbits, and bounded records."""
import ctypes as C,json,itertools,struct,unittest,sys
from pathlib import Path
from n10_geometry import Native
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'host'))
from n10_server import pattern_pose
class Pattern(Native):
 def pattern(self,mode=0,shift=0,size=8,seed=0,edges=1):
  header=self.call(40,payload=bytes([mode,shift+4,size,seed,edges]));self.assertEqual(len(header),16)
  raw=C.create_string_buffer(6144);self.lib.pattern_wire(self.state,raw);length=struct.unpack_from('>H',header,14)[0]
  self.call(41,payload=struct.pack('>H',length));self.assertEqual(raw.raw[:16],header)
  return pattern_pose(raw.raw[:length]),raw.raw[:length]
 def test_original_reset_and_exact_M8_adjacency(self):
  f=json.loads((Path(__file__).parent/'fixtures/m08.json').read_text());base,_=self.pattern()
  self.assertEqual(base['point_count'],61);self.assertEqual(base['edge_count'],108);self.assertEqual(base['edges'],f['strip']['edges'])
  axes=f['families'][0]['quantized'];rnd=lambda x:(abs(x)+16384)//32768*(-1 if x<0 else 1)
  points=[[128+rnd(sum(2*c*a for c,a in zip(v,axes[0]))*24),64-rnd(sum(2*c*a for c,a in zip(v,axes[1]))*24)] for v in f['strip']['accepted']]
  self.assertEqual(base['vertices'],points)
  shifted,_=self.pattern(shift=1);self.assertEqual(shifted['point_count'],63);self.assertNotEqual(set(base['ids']),set(shifted['ids']))
  added=set(shifted['ids'])-set(base['ids']);self.assertEqual({i for i,c in zip(shifted['ids'],shifted['colors']) if c==3},added)
  self.assertEqual({p['id'] for p in shifted['departures']},set(base['ids'])-set(shifted['ids']))
  reset,_=self.pattern();self.assertEqual(reset['vertices'],base['vertices']);self.assertEqual(reset['edges'],base['edges']);self.assertEqual(reset['ids'],base['ids'])
 def test_nested_windows_and_all_bounds(self):
  for shift in range(-4,5):
   last=set()
   for size in range(6,11):
    data,raw=self.pattern(shift=shift,size=size);ids=set(data['ids']);self.assertTrue(last<=ids);last=ids;self.assertLessEqual(len(ids),160);self.assertLessEqual(len(raw),5120)
 def test_seed_counts_and_verified_shortest_edges(self):
  for seed,k,count,edgecount in [(0,1,12,60),(1,2,60,480),(2,3,160,1440),(3,6,64,192)]:
   data,raw=self.pattern(mode=1,seed=seed);self.assertEqual(data['point_count'],count);self.assertEqual(data['source_edge_count'],edgecount)
   coordinates=[tuple(int(i//3**(5-j)%3)-1 for j in range(6)) for i in data['ids']]
   expected=set()
   for axes in itertools.combinations(range(6),k):
    for signs in itertools.product((-1,1),repeat=k):
     v=[0]*6
     for a,b in zip(axes,signs):v[a]=b
     expected.add(tuple(v))
   self.assertEqual(set(coordinates),expected)
   threshold=4 if k==6 else 2
   edges=[[i,j] for i,a in enumerate(coordinates) for j,b in enumerate(coordinates) if j>i and sum((x-y)**2 for x,y in zip(a,b))==threshold]
   self.assertEqual(data['edges'],edges)
 def test_bad_inputs_and_decoder_fail_closed(self):
  for payload in [b'',bytes([2,4,8,0,1]),bytes([0,9,8,0,1]),bytes([0,4,11,0,1]),bytes([1,4,8,4,1])]:self.call(40,payload=payload,status=1)
  data,raw=self.pattern()
  for i,value in [(0,2),(1,7),(4,9),(6,2),(9,255),(15,0),(26,1),(38,2)]:
   bad=bytearray(raw);bad[i]=value
   with self.assertRaises(ValueError):pattern_pose(bad)
if __name__=='__main__':unittest.main()

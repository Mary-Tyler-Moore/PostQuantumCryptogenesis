"""M2 coordinates/connectivity, bounded protocol, and coordinate-only replies."""
import ctypes as C,struct,sys,unittest
from pathlib import Path
from n10_geometry import Native
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'host'))
from n10_server import wireframe_pose
class Wireframes(Native):
 def test_M2_poses_edges_all_planes_and_reverse(self):
  for scene,n,e,planes in [(4,27,54,3),(5,64,192,15)]:
   self.call(35,payload=bytes([scene,0]));out=C.create_string_buffer(656);self.lib.gallery_wire(self.state,out)
   full=wireframe_pose(out.raw[:240 if scene==4 else 656],scene,True);edges=full['edges'];self.assertEqual(full['angle'],0)
   for plane in range(planes):
    for direction in [0,1,1,2,2]:
     old=full['angle'];self.call(36,payload=bytes([scene,direction,plane]));self.lib.gallery_wire(self.state,out)
     full=wireframe_pose(out.raw[:128 if scene==4 else 272],scene,False)
     self.assertNotIn('edges',full);self.assertNotIn('step',full)
     self.assertEqual(full['angle'],(old+({0:0,1:16,2:-16}[direction]))%256)
     xy=(C.c_int16*128)();edge=(C.c_uint8*384)();self.lib.m2_reference(scene,full['angle'],plane,xy,edge)
     self.assertEqual(full['vertices'],[list(xy[i:i+2]) for i in range(0,n*2,2)])
     self.assertEqual(edges,[list(edge[i:i+2]) for i in range(0,e*2,2)])
   self.assertEqual(full['angle'],0)
 def video(self):
  meta=(C.c_uint16*9)();xy=(C.c_int16*128)();edges=(C.c_uint8*384)();self.lib.video_check(self.state,meta,xy,edges)
  self.assertEqual(meta[7],1);return list(meta),[list(xy[i:i+2]) for i in range(0,meta[4]*2,2)],[list(edges[i:i+2]) for i in range(0,meta[5]*2,2)]
 def test_CRT_uses_identical_returned_pose_and_marker(self):
  for scene in (4,5):
   for cmd,payload,full in [(35,bytes([scene,0]),True),(36,bytes([scene,1,2]),False),(36,bytes([scene,2,1]),False)]:
    self.call(cmd,payload=payload);out=C.create_string_buffer(656);self.lib.gallery_wire(self.state,out)
    length=({4:240,5:656} if full else {4:128,5:272})[scene];data=wireframe_pose(out.raw[:length],scene,full)
    meta,xy,edges=self.video();self.assertEqual(xy,data['vertices']);self.assertEqual(meta[2:4],[data['angle'],data['plane']]);self.assertEqual(meta[0],scene)
    if full:self.assertEqual(edges,data['edges'])
  self.call(32,payload=b'\1\0')
  for _ in range(12):
   reply=self.call(33,payload=b'\1');meta,xy,edges=self.video();self.assertEqual(meta[0],1);self.assertEqual(meta[1],reply[3]);self.assertEqual(meta[2],reply[2]);self.assertEqual(meta[8],3)
  self.call(32,payload=b'\2\0');meta,xy,edges=self.video();self.assertEqual(meta[0],2);self.assertEqual(meta[6],0)
  self.call(37,payload=b'\2\1\0');after,points,connections=self.video();self.assertEqual(after[6],1);self.assertEqual(points,xy);self.assertEqual(connections,edges)
  self.call(31,payload=b'\1\1');meta,xy,edges=self.video();raw=self.snapshot();self.assertEqual(meta[0],0);self.assertEqual(meta[2:4],list(struct.unpack_from('>HH',raw,64)));self.assertEqual(xy,[list(struct.unpack_from('>hh',raw,i*4)) for i in range(16)])
 def test_wireframe_invalid_requests_leave_pose_unchanged(self):
  self.call(35,payload=b'\4\0');out=C.create_string_buffer(656);self.lib.gallery_wire(self.state,out);before=out.raw
  for cmd,payload in [(35,b''),(35,b'\3\0'),(35,b'\6\0'),(35,b'\4\3'),(35,b'\5\17'),(36,b'\4\3\0'),(36,b'\5\1\17'),(36,b'\4\0')]:self.call(cmd,payload=payload,status=1)
  self.lib.gallery_wire(self.state,out);self.assertEqual(out.raw,before)
 def test_decoder_rejects_count_index_plane_padding(self):
  self.call(35,payload=b'\4\0');out=C.create_string_buffer(656);self.lib.gallery_wire(self.state,out);raw=out.raw[:240]
  for offset,value in [(0,1),(1,5),(3,3),(5,28),(124,27),(239,1)]:
   bad=bytearray(raw);bad[offset]=value
   with self.assertRaises(ValueError):wireframe_pose(bad,4,True)
if __name__=='__main__':unittest.main()

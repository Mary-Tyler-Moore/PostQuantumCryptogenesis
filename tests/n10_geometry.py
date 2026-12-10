"""Actual C protocol/geometry regressions plus the shared HTTP framing suite."""
import ctypes as C
import importlib.util
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('previous',ROOT/'tests/n09_http.py')
previous=importlib.util.module_from_spec(spec);spec.loader.exec_module(previous)
class Native(previous.Native):
 @classmethod
 def setUpClass(cls):
  cls.tmp=tempfile.TemporaryDirectory();p=Path(cls.tmp.name)
  (p/'helper.c').write_text('''#include "n10_http.h"
#include "n10_video.h"
#include <stddef.h>
size_t size(void){return sizeof(N10Http);}
void max_count(N10Http *s){s->http_count=0xfffffffeu;}
unsigned used(N10Http *s){return s->used;}
void n09_init(N10Http *s){n10_init(s);}
void n09_tick(N10Http *s,uint32_t n){n10_tick(s,n);}
int n09_byte(N10Http *s,uint8_t b,uint32_t n,const char *id,uint8_t *out){return n10_byte(s,b,n,id,out);}
void snapshot(N10Http *s,uint8_t *out){n10_geometry_snapshot(&s->geometry,out);}
void pattern_wire(N10Http *s,uint8_t *out){unsigned i;for(i=0;i<s->pattern.length;i++)out[i]=s->pattern.wire[i];}
void gallery_wire(N10Http *s,uint8_t *out){unsigned i;for(i=0;i<s->gallery.length;i++)out[i]=s->gallery.wire[i];}
void m2_reference(unsigned scene,unsigned angle,unsigned plane,int16_t *out,uint8_t *edges){Mesh m;Projection p;unsigned i;geo_mesh(&m,scene==4?0:2);geo_cache(&m,&p,(uint16_t)angle,(uint16_t)plane,10);for(i=0;i<m.vertices;i++){out[i*2]=p.xy[i][0];out[i*2+1]=p.xy[i][1];}for(i=0;i<m.edges;i++){edges[i*2]=m.edge[i][0];edges[i*2+1]=m.edge[i][1];}}
static N10Video video;static Plot screen;
void video_check(N10Http *s,uint16_t *out,int16_t *xy,uint8_t *edges){unsigned i,j,n=0;n10_video_begin(&video,s);while(!n10_video_step(&video,&screen)&&n++<512){}out[0]=video.scene;out[1]=video.selected;out[2]=video.angle;out[3]=video.plane;out[4]=video.points;out[5]=video.edges;out[6]=video.visible;out[7]=(uint16_t)(video.revision==s->video_revision);for(i=0;i<video.points;i++)for(j=0;j<2;j++)xy[i*2+j]=video.xy[i][j];for(i=0;i<video.edges;i++)for(j=0;j<2;j++)edges[i*2+j]=video.edge[i][j];if(video.scene==1)out[8]=plot_get(&screen,(uint16_t)video.xy[video.selected][0],(uint16_t)video.xy[video.selected][1]);}
void pattern_video_check(N10Http *s,uint16_t *out){unsigned n=0,i,j;out[5]=0;out[6]=0;out[7]=0;n10_video_begin(&video,s);while(!n10_video_step(&video,&screen)&&n++<512){}out[0]=video.scene;out[1]=video.points;out[2]=video.edges;out[3]=(uint16_t)(video.pattern==&s->pattern);out[4]=(uint16_t)(video.revision==s->video_revision);for(i=0;i<128;i++)for(j=0;j<256;j++){uint8_t c=plot_get(&screen,(uint16_t)j,(uint16_t)i);if(c==1)out[5]++;if(c==3)out[6]++;if(c==2)out[7]++;}}
void reference(unsigned angle,unsigned plane,int16_t *out){Mesh m;Projection p;unsigned i;geo_mesh(&m,1);geo_cache(&m,&p,(uint16_t)angle,(uint16_t)(plane?0:2),4);for(i=0;i<16;i++){out[i*2]=p.xy[i][0];out[i*2+1]=p.xy[i][1];}}
''')
  subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC','-I'+str(ROOT/'src/portable'),*[str(ROOT/'src/portable'/(n+'.c')) for n in ['n10_http','n10_geometry','n10_gallery','n10_pattern','n10_video','plot','upload','n03_link','geometry','coxeter','polynomial','encoding']],str(p/'helper.c'),'-o',str(p/'geometry.so')],check=True)
  cls.lib=C.CDLL(str(p/'geometry.so'));cls.lib.size.restype=C.c_size_t
  for name in ['n09_init','max_count','used']:getattr(cls.lib,name).argtypes=[C.c_void_p]
  cls.lib.n09_tick.argtypes=[C.c_void_p,C.c_uint32]
  cls.lib.n09_byte.argtypes=[C.c_void_p,C.c_uint8,C.c_uint32,C.c_char_p,C.c_void_p]
  cls.lib.snapshot.argtypes=[C.c_void_p,C.c_void_p]
  cls.lib.pattern_video_check.argtypes=[C.c_void_p,C.c_void_p]
  cls.lib.pattern_wire.argtypes=[C.c_void_p,C.c_void_p]
  cls.lib.gallery_wire.argtypes=[C.c_void_p,C.c_void_p]
  cls.lib.video_check.argtypes=[C.c_void_p,C.c_void_p,C.c_void_p,C.c_void_p]
  cls.lib.m2_reference.argtypes=[C.c_uint,C.c_uint,C.c_uint,C.c_void_p,C.c_void_p]
  cls.lib.reference.argtypes=[C.c_uint,C.c_uint,C.c_void_p]
 def snapshot(self):
  raw=C.create_string_buffer(80);self.lib.snapshot(self.state,raw);return raw.raw
 def test_known_pose_both_planes_and_wrap(self):
  angle=0
  for plane in [0,1]:
   for _ in range(32):
    self.call(31,payload=bytes([1,plane]));angle=(angle+8)%256
    raw=self.snapshot();ref=(C.c_int16*32)();self.lib.reference(angle,plane,ref)
    self.assertEqual(struct.unpack('>32h',raw[:64]),tuple(ref))
    self.assertEqual(struct.unpack('>HHI',raw[64:72]),(angle,plane,self.now))
    self.assertEqual(raw[76:],bytes(4))
 def test_invalid_geometry_and_removed_commands(self):
  before=self.snapshot()
  for p in [b'',b'\1',b'\2\0',b'\0\2',b'\1\1\0']:self.call(31,payload=p,status=1)
  for cmd in [32,33,34]:self.call(cmd,status=1)
  self.call(30,status=2)
  self.assertEqual(self.snapshot(),before)
 def test_gallery_protocol_bounds_and_backward_tesseract(self):
  for payload in [b'',b'\0\0',b'\4\0',b'\3\2',b'\3\21',b'\1\1']:
   self.call(32,payload=payload,status=1)
  self.call(32,payload=b'\1\0')
  for _ in range(12):
   h=self.call(33,payload=b'\1');self.assertEqual(len(h),16)
  self.assertEqual(h[2:4],b'\0\0')
  self.call(34,payload=b'\0');self.assertEqual(struct.unpack_from('>H',self.snapshot(),64)[0],248)
 def test_paused_plane_switch_and_exact_retry(self):
  self.call(31,payload=b'\1\0');before=self.snapshot()
  self.assertEqual(struct.unpack_from('>H',before,64)[0],8)
  self.feed(self.wire);self.assertEqual(self.snapshot(),before)
  self.call(31,payload=b'\0\1');after=self.snapshot()
  self.assertEqual(struct.unpack_from('>HH',after,64),(8,1))
  self.assertNotEqual(before[:64],after[:64])
  self.call(7);self.assertEqual(self.snapshot(),after)
if __name__=='__main__':unittest.main()

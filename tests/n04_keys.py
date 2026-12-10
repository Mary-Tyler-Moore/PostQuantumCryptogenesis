"""Focused N4 tests: actual keygen buffers, fixture comparisons, policy and wiping."""
import ctypes as C
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'host'))
import n04_keys as host
from n03_link import encode,decode,compare

class Native(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.tmp=tempfile.TemporaryDirectory();p=Path(cls.tmp.name)
  (p/'helper.c').write_text('''#include "n04_link.h"
size_t test_size(void){return sizeof(N04Link);}
uint32_t test_field(N04Link *s,int i){switch(i){case 0:return s->executed;case 1:return s->seed_cursor;case 2:return s->handle;case 3:return s->job;case 4:return s->policy;case 5:return s->selftest;case 6:return s->cached;default:return s->cursor;}}
int test_zero(N04Link *s){size_t i;const uint8_t *w=(const uint8_t*)&s->workspace;for(i=0;i<64;i++)if(s->seeds[i])return 0;for(i=0;i<800;i++)if(s->ek[i])return 0;for(i=0;i<1632;i++)if(s->dk[i])return 0;for(i=0;i<sizeof(s->workspace);i++)if(w[i])return 0;return 1;}
int test_seed_zero(N04Link *s){size_t i;for(i=0;i<64;i++)if(s->seeds[i])return 0;return 1;}
int test_cache_zero(N04Link *s){size_t i;for(i=0;i<40;i++)if(s->input[i]||s->previous[i]||s->reply[i])return 0;return 1;}
void test_flip(N04Link *s){s->ek[0]^=1;}
''')
  sources=['n04_link','n03_link','keygen','encoding','polynomial','ntt','sampling','sponge','sponge_phases']
  subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC','-I'+str(ROOT/'src/portable'),*[str(ROOT/f'src/portable/{s}.c') for s in sources],str(p/'helper.c'),'-o',str(p/'n04.so')],check=True)
  cls.lib=C.CDLL(str(p/'n04.so'));cls.lib.test_size.restype=C.c_size_t
  for name in ['n04_init','test_zero','test_seed_zero','test_cache_zero','test_flip']:getattr(cls.lib,name).argtypes=[C.c_void_p]
  cls.lib.n04_compute.argtypes=[C.c_void_p,C.c_void_p]
  cls.lib.test_field.argtypes=[C.c_void_p,C.c_int];cls.lib.test_field.restype=C.c_uint32
  cls.lib.n04_tick.argtypes=[C.c_void_p,C.c_uint32]
  cls.lib.n04_byte.argtypes=[C.c_void_p,C.c_uint8,C.c_uint32,C.c_char_p,C.c_void_p]
  cls.fixtures=json.loads((ROOT/'tests/fixtures/m05.json').read_text())
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def setUp(self):
  self.s=C.create_string_buffer(self.lib.test_size());self.lib.n04_init(self.s);self.now=1;self.id=1;self.token=0x19283746
  self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)))
 def feed(self,wire):
  responses=[]
  for b in wire:
   out=C.create_string_buffer(40)
   if self.lib.n04_byte(self.s,b,self.now,b'0123456789ab',out):responses.append(out.raw)
  return responses
 def call(self,cmd,kind=0,total=0,offset=0,payload=b'',status=0):
  self.id+=1;self.wire=encode(cmd,self.id,self.token,kind,total,offset,payload)
  r=decode(self.feed(self.wire)[0]);self.assertEqual(r['status'],status);return r
 def generate(self,selector):
  r=self.call(10,payload=bytes([selector]));handle=int.from_bytes(r['payload'],'big')
  self.assertEqual(self.lib.n04_compute(self.s,None),1);self.assertTrue(self.lib.test_seed_zero(self.s));return handle
 def download(self,handle,kind,length):
  h=struct.pack('>I',handle);self.call(5,kind,length,0,h);data=b''
  for offset in range(0,length,16):data+=self.call(6,kind,length,offset,h)['payload']
  return bytes(data)
 def test_named_sequence_full_buffers(self):
  first=None
  for selector,name in [(0,'ACVP-1-1'),(1,'NATIVE-Z0'),(0,'ACVP-1-1')]:
   handle=self.generate(selector);fixture=next(f for f in self.fixtures if f['id']==name)
   keys=(self.download(handle,10,800),self.download(handle,11,1632))
   for key,actual in zip(['ek','dk'],keys):compare(actual,bytes.fromhex(fixture[key]))
   if name=='ACVP-1-1':
    if first is None:first=keys
    else:self.assertEqual(keys,first)
 def test_download_reads_generated_array(self):
  h=self.generate(0);self.lib.test_flip(self.s)
  data=self.download(h,10,800);expected=bytes.fromhex(self.fixtures[0]['ek'])
  self.assertEqual(data[0],expected[0]^1)
 def test_ack_then_compute_duplicate_no_regeneration(self):
  ack=self.call(10,payload=b'\0');wire=self.wire
  self.assertEqual(self.lib.test_field(self.s,0),0)
  self.assertEqual(self.lib.n04_compute(self.s,None),1)
  duplicate=decode(self.feed(wire)[0]);self.assertEqual(duplicate['payload'],ack['payload'])
  self.assertEqual(self.lib.n04_compute(self.s,None),0);self.assertEqual(self.lib.test_field(self.s,0),1)
 def test_selftest_and_clearing(self):
  self.call(14);self.lib.n04_compute(self.s,None)
  self.assertEqual(self.lib.test_field(self.s,5),1);self.assertTrue(self.lib.test_zero(self.s))
  self.generate(0);self.call(7);self.assertTrue(self.lib.test_zero(self.s));self.assertEqual(self.lib.test_field(self.s,2),0)
 def test_fresh_private_denied_seed_cache_wiped(self):
  f=next(f for f in self.fixtures if f['id']=='NATIVE-Z0');seed=bytes.fromhex(f['d']+f['z'])
  self.call(11)
  for off in range(0,64,16):
   self.call(12,total=64,offset=off,payload=seed[off:off+16]);wire=self.wire
   self.assertTrue(self.lib.test_cache_zero(self.s));self.assertEqual(self.lib.test_field(self.s,6),0)
   self.assertEqual(decode(self.feed(wire)[0])['status'],4)
  handle=int.from_bytes(self.call(13)['payload'],'big');self.lib.n04_compute(self.s,None)
  self.assertEqual(self.download(handle,10,800),bytes.fromhex(f['ek']))
  self.call(5,11,1632,0,struct.pack('>I',handle),status=9)
  self.call(6,11,1632,0,struct.pack('>I',handle),status=9)
  self.assertTrue(self.lib.test_seed_zero(self.s));self.call(7);self.assertTrue(self.lib.test_zero(self.s))
 def test_expiry_session_replacement_and_stale_handle(self):
  h=self.generate(0);self.call(5,11,1632,0,struct.pack('>I',h))
  old=self.token;self.token=0x77334422;self.id=1;self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)))
  self.assertTrue(self.lib.test_zero(self.s))
  self.assertEqual(decode(self.feed(encode(6,2,old,11,1632,0,struct.pack('>I',h)))[0])['status'],3)
  self.call(11);self.call(12,total=64,payload=b'a'*16);self.now=121;self.lib.n04_tick(self.s,self.now)
  self.assertTrue(self.lib.test_zero(self.s));self.assertTrue(self.lib.test_cache_zero(self.s))
 def test_seed_gap_and_keygen_incomplete(self):
  self.call(11);self.call(12,total=64,offset=1,payload=b'123',status=6)
  self.call(13,status=6);self.assertEqual(self.lib.n04_compute(self.s,None),0)

class Sensitive(unittest.TestCase):
 def test_memfd_canary_success_and_failure(self):
  with tempfile.TemporaryDirectory() as tmp:
   root=Path(tmp);vendor=root/'vendor';vendor.mkdir();out=root/'output'
   (vendor/'edlink.py').write_text('''import sys,os,stat,binascii
from pathlib import Path
args=sys.argv;request=Path(args[args.index('fifowr')+2]);data=bytearray(request.read_bytes())
assert stat.S_IMODE(request.stat().st_mode)==0o600
print(bytes(data).hex());print(bytes(data).hex(),file=sys.stderr)
if (Path(__file__).parent/'zero-error').exists():print('ERROR: '+bytes(data).hex(),file=sys.stderr)
if (Path(__file__).parent/'fail').exists():sys.exit(7)
data[3]=2;data[15]=0;data[22:38]=bytes(16);data[38:]=binascii.crc_hqx(data[:38],65535).to_bytes(2,'big')
i=args.index('usbrd');Path(args[i+args[i:].index('--file')+1]).write_bytes(data)
''')
   c=host.KeyClient(vendor,'/dev/null',out,'0123456789ab');c.token=0x19283746;c.request_id=1
   try:
    with self.assertRaises(ValueError):c.transaction(encode(12,2,c.token,total=64,payload=b'a'*16))
    initial=len(list(Path('/proc/self/fd').iterdir()));seed=host.canary_inputs();self.assertEqual(len(seed),64)
    for off in range(0,64,16):c.sensitive_seed(seed,off)
    (vendor/'fail').touch()
    with self.assertRaisesRegex(RuntimeError,'inputs redacted'):c.sensitive_seed(seed,0)
    (vendor/'fail').unlink();(vendor/'zero-error').touch()
    with self.assertRaisesRegex(RuntimeError,'inputs redacted'):c.sensitive_seed(seed,0)
    self.assertEqual(len(list(Path('/proc/self/fd').iterdir())),initial)
    self.assertEqual(host.scan_canary(out)['canary_artifact_matches'],0);host.wipe(seed)
    self.assertFalse(any(seed))
   finally:c.close()
 def test_seed_wiped_when_start_fails(self):
  c=object.__new__(host.KeyClient)
  def fail(*args,**kwargs):raise RuntimeError('start failed')
  c.call=fail;seed=host.canary_inputs()
  with self.assertRaises(RuntimeError):c.seed_assembly(seed)
  self.assertFalse(any(seed))
 def test_os_inputs_mutable_and_wipe(self):
  seed=host.fresh_inputs();self.assertEqual(len(seed),64);self.assertTrue(any(seed));host.wipe(seed);self.assertFalse(any(seed))

if __name__=='__main__':unittest.main()

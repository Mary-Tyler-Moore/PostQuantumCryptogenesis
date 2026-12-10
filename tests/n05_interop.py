"""Focused N5 tests: actual keygen buffers, fixture comparisons, policy and wiping."""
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
  (p/'helper.c').write_text('''#include "n05_link.h"
size_t test_size(void){return sizeof(N05Link);}
uint32_t test_field(N05Link *s,int i){switch(i){case 0:return s->executed;case 1:return s->seed_cursor;case 2:return s->handle;case 3:return s->job;case 4:return s->policy;case 5:return s->selftest;case 6:return s->cached;default:return s->cursor;}}
int test_zero(N05Link *s){size_t i;const uint8_t *w=(const uint8_t*)&s->workspace;for(i=0;i<64;i++)if(s->seeds[i])return 0;for(i=0;i<800;i++)if(s->ek[i])return 0;for(i=0;i<1632;i++)if(s->dk[i])return 0;for(i=0;i<sizeof(s->workspace);i++)if(w[i])return 0;for(i=0;i<768;i++)if(s->ciphertext[i])return 0;for(i=0;i<32;i++)if(s->secret[i]||s->message[i])return 0;return 1;}
int test_seed_zero(N05Link *s){size_t i;for(i=0;i<64;i++)if(s->seeds[i])return 0;return 1;}
int test_cache_zero(N05Link *s){size_t i;for(i=0;i<40;i++)if(s->input[i]||s->previous[i]||s->reply[i])return 0;return 1;}
void test_flip(N05Link *s){s->ek[0]^=1;}
''')
  sources=['n05_link','n03_link','kem','keygen','encoding','polynomial','ntt','sampling','sponge','sponge_phases']
  subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC','-I'+str(ROOT/'src/portable'),*[str(ROOT/f'src/portable/{s}.c') for s in sources],str(p/'helper.c'),'-o',str(p/'n04.so')],check=True)
  cls.lib=C.CDLL(str(p/'n04.so'));cls.lib.test_size.restype=C.c_size_t
  for name in ['n05_init','test_zero','test_seed_zero','test_cache_zero','test_flip']:getattr(cls.lib,name).argtypes=[C.c_void_p]
  cls.lib.n05_compute.argtypes=[C.c_void_p,C.c_void_p]
  cls.lib.test_field.argtypes=[C.c_void_p,C.c_int];cls.lib.test_field.restype=C.c_uint32
  cls.lib.n05_tick.argtypes=[C.c_void_p,C.c_uint32]
  cls.lib.n05_byte.argtypes=[C.c_void_p,C.c_uint8,C.c_uint32,C.c_char_p,C.c_void_p]
  cls.fixtures=json.loads((ROOT/'tests/fixtures/m05.json').read_text())
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def setUp(self):
  self.s=C.create_string_buffer(self.lib.test_size());self.lib.n05_init(self.s);self.now=1;self.id=1;self.token=0x19283746
  self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)))
 def feed(self,wire):
  responses=[]
  for b in wire:
   out=C.create_string_buffer(40)
   if self.lib.n05_byte(self.s,b,self.now,b'0123456789ab',out):responses.append(out.raw)
  return responses
 def call(self,cmd,kind=0,total=0,offset=0,payload=b'',status=0):
  self.id+=1;self.wire=encode(cmd,self.id,self.token,kind,total,offset,payload)
  r=decode(self.feed(self.wire)[0]);self.assertEqual(r['status'],status);return r
 def generate(self,selector):
  r=self.call(10,payload=bytes([selector]));handle=int.from_bytes(r['payload'],'big')
  self.assertEqual(self.lib.n05_compute(self.s,None),1);self.assertTrue(self.lib.test_seed_zero(self.s));return handle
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
  self.assertEqual(self.lib.n05_compute(self.s,None),1)
  duplicate=decode(self.feed(wire)[0]);self.assertEqual(duplicate['payload'],ack['payload'])
  self.assertEqual(self.lib.n05_compute(self.s,None),0);self.assertEqual(self.lib.test_field(self.s,0),1)
 def test_selftest_and_clearing(self):
  self.call(14);self.lib.n05_compute(self.s,None)
  self.assertEqual(self.lib.test_field(self.s,5),1);self.assertTrue(self.lib.test_zero(self.s))
  self.generate(0);self.call(7);self.assertTrue(self.lib.test_zero(self.s));self.assertEqual(self.lib.test_field(self.s,2),0)
 def test_fresh_private_denied_seed_cache_wiped(self):
  f=next(f for f in self.fixtures if f['id']=='NATIVE-Z0');seed=bytes.fromhex(f['d']+f['z'])
  self.call(11)
  for off in range(0,64,16):
   self.call(12,total=64,offset=off,payload=seed[off:off+16]);wire=self.wire
   self.assertTrue(self.lib.test_cache_zero(self.s));self.assertEqual(self.lib.test_field(self.s,6),0)
   self.assertEqual(decode(self.feed(wire)[0])['status'],4)
  handle=int.from_bytes(self.call(13)['payload'],'big');self.lib.n05_compute(self.s,None)
  self.assertEqual(self.download(handle,10,800),bytes.fromhex(f['ek']))
  self.call(5,11,1632,0,struct.pack('>I',handle),status=9)
  self.call(6,11,1632,0,struct.pack('>I',handle),status=9)
  self.assertTrue(self.lib.test_seed_zero(self.s));self.call(7);self.assertTrue(self.lib.test_zero(self.s))
 def test_expiry_session_replacement_and_stale_handle(self):
  h=self.generate(0);self.call(5,11,1632,0,struct.pack('>I',h))
  old=self.token;self.token=0x77334422;self.id=1;self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)))
  self.assertTrue(self.lib.test_zero(self.s))
  self.assertEqual(decode(self.feed(encode(6,2,old,11,1632,0,struct.pack('>I',h)))[0])['status'],3)
  self.call(11);self.call(12,total=64,payload=b'a'*16);self.now=121;self.lib.n05_tick(self.s,self.now)
  self.assertTrue(self.lib.test_zero(self.s));self.assertTrue(self.lib.test_cache_zero(self.s))
 def test_seed_gap_and_keygen_incomplete(self):
  self.call(11);self.call(12,total=64,offset=1,payload=b'123',status=6)
  self.call(13,status=6);self.assertEqual(self.lib.n05_compute(self.s,None),0)

 def upload(self,handle,kind,data):
  self.call(15,kind,len(data),0,struct.pack('>I',handle))
  for off in range(0,len(data),16):self.call(16,kind,len(data),off,data[off:off+16])
 def compute_kem(self,handle,command):
  ack=self.call(command,payload=struct.pack('>I',handle));wire=self.wire
  self.assertEqual(self.lib.n05_compute(self.s,None),1)
  self.assertEqual(decode(self.feed(wire)[0])['payload'],ack['payload'])
  self.assertEqual(self.lib.n05_compute(self.s,None),0)
  return self.call(8,kind=4)['payload']
 def test_both_directions_actual_ciphertext_and_modified(self):
  lab=json.loads((ROOT/'tests/fixtures/m07.json').read_text())['lab'];h=self.generate(0)
  self.upload(h,12,bytes.fromhex(lab['c']));p=self.compute_kem(h,18);self.assertEqual(p[9],0)
  self.assertEqual(self.download(h,13,32),bytes.fromhex(lab['k']))
  self.assertTrue(self.lib.test_cache_zero(self.s))
  self.upload(h,12,bytes.fromhex(lab['modified_c']));p=self.compute_kem(h,18);self.assertEqual(p[9],0)
  self.assertEqual(self.download(h,13,32),bytes.fromhex(lab['modified_k']))
  self.call(7);h=int.from_bytes(self.call(19)['payload'],'big')
  self.upload(h,10,bytes.fromhex(self.fixtures[0]['ek']));self.upload(h,14,bytes.fromhex(lab['m']))
  p=self.compute_kem(h,17);self.assertEqual(p[9],0)
  c=self.download(h,12,768);self.assertEqual(c,bytes.fromhex(lab['c']))
  self.assertEqual(self.download(h,13,32),bytes.fromhex(lab['k']))
 def test_duplicate_chunk_offset_bounds_and_clear(self):
  h=self.generate(0);hb=struct.pack('>I',h)
  self.call(15,12,768,0,struct.pack('>I',h+1),status=6)
  self.call(15,12,768,0,hb)
  self.call(16,12,768,0,b'a'*16);wire=self.wire
  self.assertEqual(decode(self.feed(wire)[0])['status'],0)
  self.assertEqual(self.lib.test_field(self.s,7),16)
  self.call(16,12,768,0,b'b'*16,status=6)
  self.call(16,12,768,769,b'b',status=6)
  self.call(7);self.assertTrue(self.lib.test_zero(self.s));self.assertTrue(self.lib.test_seed_zero(self.s))
 def test_lengths_gaps_incomplete_noncanonical_key(self):
  h=int.from_bytes(self.call(19)['payload'],'big');hb=struct.pack('>I',h)
  for kind,n in [(10,799),(10,801),(12,767),(12,769),(14,31),(14,33)]:self.call(15,kind,n,0,hb,status=6)
  self.call(15,10,800,0,hb);self.call(16,10,800,16,b'a'*16,status=6)
  self.call(17,payload=hb,status=6);self.call(7)
  h=int.from_bytes(self.call(19)['payload'],'big');ek=bytearray.fromhex(self.fixtures[0]['ek']);ek[0]=1;ek[1]=(ek[1]&240)|13
  self.upload(h,10,ek);self.upload(h,14,bytes(32));p=self.compute_kem(h,17);self.assertEqual(p[9],2)
  self.call(5,13,32,0,struct.pack('>I',h),status=6)
  self.call(7);self.assertTrue(self.lib.test_zero(self.s))

class Host(unittest.TestCase):
 def test_library_kdf_aead_known_answers(self):
  from n05_crypto import ApplicationCrypto
  a=ApplicationCrypto();k=a.hkdf(bytearray.fromhex('0b'*22),bytes.fromhex('000102030405060708090a0b0c'),bytes.fromhex('f0f1f2f3f4f5f6f7f8f9'),42)
  self.assertEqual(k.hex(),'3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865')
  c,t=a.gcm(bytearray(32),bytes(12),bytes(16),b'')
  self.assertEqual(c.hex(),'cea7403d4d606b6e074ec5d3baf39d18');self.assertEqual(t.hex(),'d0d1c8a799996bf0265b98b5d48ab919')
  self.assertEqual(a.gcm(bytearray(32),bytes(12),c,b'',t),bytes(16));t[0]^=1
  with self.assertRaisesRegex(ValueError,'authentication failed'):a.gcm(bytearray(32),bytes(12),c,b'',t)
 def test_transient_transport_and_zero_exit_error(self):
  from n05_transport import Client
  with tempfile.TemporaryDirectory() as tmp:
   root=Path(tmp);vendor=root/'vendor';vendor.mkdir();out=root/'output';canary=b'N5-SECRET-CANARY'
   (vendor/'edlink.py').write_text("""import sys,stat,binascii
from pathlib import Path
args=sys.argv;request=Path(args[args.index('fifowr')+2]);data=bytearray(request.read_bytes())
assert stat.S_IMODE(request.stat().st_mode)==0o600
print(bytes(data).hex());print(bytes(data).hex(),file=sys.stderr)
if (Path(__file__).parent/'zero-error').exists():print('ERROR: '+bytes(data).hex(),file=sys.stderr)
if (Path(__file__).parent/'fail').exists():sys.exit(7)
data[3]=2;data[38:]=binascii.crc_hqx(data[:38],65535).to_bytes(2,'big')
if (Path(__file__).parent/'extra').exists():data+=b'X'
i=args.index('usbrd');Path(args[i+args[i:].index('--file')+1]).write_bytes(data)
""")
   c=Client(vendor,'/dev/null',out,'0123456789ab');c.token=0x12345678
   try:
    fds=len(list(Path('/proc/self/fd').iterdir()))
    self.assertEqual(c.call(9,payload=canary),canary)
    for error in ('zero-error','fail','extra'):
     (vendor/error).touch()
     with self.assertRaisesRegex(RuntimeError,'redacted'):c.call(9,payload=canary)
     (vendor/error).unlink()
    self.assertEqual(len(list(Path('/proc/self/fd').iterdir())),fds)
    for f in out.rglob('*'):
     if f.is_file():self.assertNotIn(canary,f.read_bytes());self.assertNotIn(canary.hex().encode(),f.read_bytes())
   finally:c.close()

if __name__=='__main__':unittest.main()

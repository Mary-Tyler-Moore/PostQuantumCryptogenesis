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
  (p/'helper.c').write_text('''#include "n06_link.h"
size_t test_size(void){return sizeof(N06Link);}
uint32_t test_field(N06Link *s,int i){switch(i){case 0:return s->executed;case 1:return s->seed_cursor;case 2:return s->handle;case 3:return s->job;case 4:return s->policy;case 5:return s->selftest;case 6:return s->cached;default:return s->cursor;}}
int test_zero(N06Link *s){size_t i;const uint8_t *w=(const uint8_t*)&s->workspace;for(i=0;i<64;i++)if(s->seeds[i])return 0;for(i=0;i<800;i++)if(s->ek[i])return 0;for(i=0;i<1632;i++)if(s->dk[i])return 0;for(i=0;i<sizeof(s->workspace);i++)if(w[i])return 0;for(i=0;i<768;i++)if(s->ciphertext[i])return 0;for(i=0;i<32;i++)if(s->secret[i]||s->message[i])return 0;return 1;}
int test_seed_zero(N06Link *s){size_t i;for(i=0;i<64;i++)if(s->seeds[i])return 0;return 1;}
int test_cache_zero(N06Link *s){size_t i;for(i=0;i<40;i++)if(s->input[i]||s->previous[i]||s->reply[i])return 0;return 1;}
void test_flip(N06Link *s){s->ek[0]^=1;}
''')
  sources=['n06_link','n03_link','kem','keygen','encoding','polynomial','ntt','sampling','sponge','sponge_phases']
  subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC','-I'+str(ROOT/'src/portable'),*[str(ROOT/f'src/portable/{s}.c') for s in sources],str(p/'helper.c'),'-o',str(p/'n04.so')],check=True)
  cls.lib=C.CDLL(str(p/'n04.so'));cls.lib.test_size.restype=C.c_size_t
  for name in ['n06_init','test_zero','test_seed_zero','test_cache_zero','test_flip']:getattr(cls.lib,name).argtypes=[C.c_void_p]
  cls.lib.n06_compute.argtypes=[C.c_void_p,C.c_void_p]
  cls.lib.test_field.argtypes=[C.c_void_p,C.c_int];cls.lib.test_field.restype=C.c_uint32
  cls.lib.n06_tick.argtypes=[C.c_void_p,C.c_uint32]
  cls.lib.n06_byte.argtypes=[C.c_void_p,C.c_uint8,C.c_uint32,C.c_char_p,C.c_void_p]
  cls.fixtures=json.loads((ROOT/'tests/fixtures/m05.json').read_text())
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def setUp(self):
  self.s=C.create_string_buffer(self.lib.test_size());self.lib.n06_init(self.s);self.now=1;self.id=1;self.token=0x19283746
  self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)))
 def feed(self,wire):
  responses=[]
  for b in wire:
   out=C.create_string_buffer(40)
   if self.lib.n06_byte(self.s,b,self.now,b'0123456789ab',out):responses.append(out.raw)
  return responses
 def call(self,cmd,kind=0,total=0,offset=0,payload=b'',status=0):
  self.id+=1;self.wire=encode(cmd,self.id,self.token,kind,total,offset,payload)
  r=decode(self.feed(self.wire)[0]);self.assertEqual(r['status'],status);return r
 def generate(self,selector):
  r=self.call(10,payload=bytes([selector]));handle=int.from_bytes(r['payload'],'big')
  self.assertEqual(self.lib.n06_compute(self.s,None),1);self.assertTrue(self.lib.test_seed_zero(self.s));return handle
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
  self.assertEqual(self.lib.n06_compute(self.s,None),1)
  duplicate=decode(self.feed(wire)[0]);self.assertEqual(duplicate['payload'],ack['payload'])
  self.assertEqual(self.lib.n06_compute(self.s,None),0);self.assertEqual(self.lib.test_field(self.s,0),1)
 def test_selftest_and_clearing(self):
  self.call(14);self.lib.n06_compute(self.s,None)
  self.assertEqual(self.lib.test_field(self.s,5),1);self.assertTrue(self.lib.test_zero(self.s))
  self.generate(0);self.call(7);self.assertTrue(self.lib.test_zero(self.s));self.assertEqual(self.lib.test_field(self.s,2),0)
 def test_fresh_private_denied_seed_cache_wiped(self):
  f=next(f for f in self.fixtures if f['id']=='NATIVE-Z0');seed=bytes.fromhex(f['d']+f['z'])
  self.call(11)
  for off in range(0,64,16):
   self.call(12,total=64,offset=off,payload=seed[off:off+16]);wire=self.wire
   self.assertTrue(self.lib.test_cache_zero(self.s));self.assertEqual(self.lib.test_field(self.s,6),0)
   self.assertEqual(decode(self.feed(wire)[0])['status'],4)
  handle=int.from_bytes(self.call(13)['payload'],'big');self.lib.n06_compute(self.s,None)
  self.assertEqual(self.download(handle,10,800),bytes.fromhex(f['ek']))
  self.call(5,11,1632,0,struct.pack('>I',handle),status=9)
  self.call(6,11,1632,0,struct.pack('>I',handle),status=9)
  self.assertTrue(self.lib.test_seed_zero(self.s));self.call(7);self.assertTrue(self.lib.test_zero(self.s))
 def test_expiry_session_replacement_and_stale_handle(self):
  h=self.generate(0);self.call(5,11,1632,0,struct.pack('>I',h))
  old=self.token;self.token=0x77334422;self.id=1;self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)))
  self.assertTrue(self.lib.test_zero(self.s))
  self.assertEqual(decode(self.feed(encode(6,2,old,11,1632,0,struct.pack('>I',h)))[0])['status'],3)
  self.call(11);self.call(12,total=64,payload=b'a'*16);self.now=121;self.lib.n06_tick(self.s,self.now)
  self.assertTrue(self.lib.test_zero(self.s));self.assertTrue(self.lib.test_cache_zero(self.s))
 def test_seed_gap_and_keygen_incomplete(self):
  self.call(11);self.call(12,total=64,offset=1,payload=b'123',status=6)
  self.call(13,status=6);self.assertEqual(self.lib.n06_compute(self.s,None),0)

 def upload(self,handle,kind,data):
  self.call(15,kind,len(data),0,struct.pack('>I',handle))
  for off in range(0,len(data),16):self.call(16,kind,len(data),off,data[off:off+16])
 def compute_kem(self,handle,command):
  ack=self.call(command,payload=struct.pack('>I',handle));wire=self.wire
  self.assertEqual(self.lib.n06_compute(self.s,None),1)
  self.assertEqual(decode(self.feed(wire)[0])['payload'],ack['payload'])
  self.assertEqual(self.lib.n06_compute(self.s,None),0)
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
 def test_signed_multiply_command20_and_retained_key(self):
  h=self.generate(0)
  for a,b in [(-123,45),(-32768,-1),(-32768,-32768),(32767,32767),(-32768,32767),(0,-32768)]:
   reply=self.call(20,payload=struct.pack('>hh',a,b))
   self.assertEqual(struct.unpack('>i',reply['payload'])[0],a*b)
   self.assertEqual(self.lib.test_field(self.s,2),h)
  self.call(20,payload=b'123',status=1)
  self.assertEqual(self.download(h,10,800),bytes.fromhex(self.fixtures[0]['ek']))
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


import http.client,threading,time
from n06_server import Operations,Server
class FakeDevice:
 def __init__(self):self.hellos=0;self.clears=0;self.closed=False;self.actual_build='0123456789ab';self.completed=0;self.retained=False;self.gate=threading.Event();self.began=time.monotonic()
 def hello(self):self.hellos+=1;self.retained=False
 def status(self):self.completed+=1;return dict(uptime_vb=int((time.monotonic()-self.began)*60),completed=self.completed)
 def multiply(self,a,b):self.completed+=1;return dict(product=a*b,device_request_id=self.completed,native_vblanks=None)
 def verified_keygen(self):
  self.gate.wait(3);self.retained=True;self.completed+=1
  return dict(fixture='ACVP-1-1',public_comparison={'matched':800,'total':800},private_comparison={'matched':1632,'total':1632},verified=True,verification={'backend':'verify','method':'test fake'},device_request_id=self.completed,native_vblanks=683)
 def clear(self):self.clears+=1;self.retained=False
 def close(self):self.closed=True
class API(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory();self.root=Path(self.tmp.name);self.port=self.root/'device';self.device=FakeDevice();self.ops=Operations(lambda:self.device,self.port,self.root/'server.jsonl',ttl=10,poll=0.05);self.server=Server(0,self.ops);self.thread=threading.Thread(target=self.server.serve_forever,daemon=True);self.thread.start();self.ops.start()
 def tearDown(self):
  self.device.gate.set();self.server.shutdown();self.server.server_close();self.ops.stop();self.tmp.cleanup()
 def request(self,method,path,data=None,headers=None,raw=None):
  base={'Host':self.server.authority,'Origin':self.server.origin,'Content-Type':'application/json'};base.update(headers or {})
  c=http.client.HTTPConnection('127.0.0.1',self.server.server_port,timeout=5);body=raw if raw is not None else json.dumps(data) if data is not None else None
  c.request(method,path,body,base);r=c.getresponse();b=r.read();status=r.status;c.close()
  return status,json.loads(b) if path!='/' else b
 def connected(self):
  self.port.touch();self.wait(lambda:self.ops.snapshot()['connection']=='connected')
 def wait(self,predicate):
  until=time.monotonic()+4
  while time.monotonic()<until:
   if predicate():return
   time.sleep(0.01)
  self.fail('condition timed out')
 def test_offline_and_input_validation(self):
  self.assertEqual(self.request('GET','/api/status')[1]['connection'],'unavailable')
  self.assertEqual(self.request('POST','/api/multiply',{'a':-123,'b':45})[0],503)
  for data in [{'a':True,'b':1},{'a':32768,'b':1},{'a':1.0,'b':2},{'a':'1','b':2},{'a':1,'b':2,'backend':'software'},[],None]:
   self.assertEqual(self.request('POST','/api/multiply',data,raw='null' if data is None else None)[0],400)
  for raw in ('{','{"a":1,"a":2,"b":3}','{"a":NaN,"b":2}'):
   self.assertEqual(self.request('POST','/api/multiply',raw=raw)[0],400)
  self.assertEqual(self.request('POST','/api/keygen',{'fixture':'NATIVE-Z0'})[0],400)
  self.assertEqual(self.request('POST','/api/keygen',raw=' '*1025)[0],413)
  for headers in [{'Host':'evil.example'},{'Origin':'https://evil.example'},{'Origin':'null'},{'Content-Type':'text/plain'}]:
   self.assertIn(self.request('POST','/api/multiply',{'a':1,'b':2},headers=headers)[0],(403,415))
  for method,path in [('GET','/api/multiply'),('PUT','/api/status'),('POST','/api/status'),('OPTIONS','/api/keygen')]:self.assertEqual(self.request(method,path,{} if method=='POST' else None)[0],405)
  self.assertEqual(self.device.hellos,0);self.assertEqual(self.request('GET','/')[0],200)
 def test_async_busy_polling_retention_and_expiry(self):
  self.connected();start=time.monotonic();status,job=self.request('POST','/api/keygen',{'fixture':'ACVP-1-1'})
  self.assertEqual(status,202);self.assertLess(time.monotonic()-start,0.5);jid=job['request_id']
  self.assertEqual(self.request('POST','/api/multiply',{'a':1,'b':2})[0],409)
  for _ in range(5):self.request('GET','/api/status');self.request('GET','/api/jobs/'+jid);self.request('GET','/')
  self.assertEqual(self.device.hellos,1);self.assertEqual(self.device.clears,0)
  self.device.gate.set();self.wait(lambda:self.ops.get_job(jid)['state']=='succeeded');self.assertTrue(self.device.retained)
  for _ in range(5):self.request('GET','/api/status');self.request('GET','/api/jobs/'+jid)
  self.assertEqual(self.device.hellos,1);self.assertEqual(self.device.clears,0);self.assertTrue(self.device.retained)
  data=json.dumps(self.request('GET','/api/jobs/'+jid)[1]);self.assertNotIn('handle',data);self.assertNotIn('session',data);self.assertNotIn('private_key',data)
  self.ops.ttl=0.01;time.sleep(0.03);self.assertEqual(self.request('GET','/api/jobs/'+jid)[0],404)
 def test_disconnect_no_stale_result_reconnect(self):
  self.connected();_,job=self.request('POST','/api/multiply',{'a':-123,'b':45});jid=job['request_id'];self.wait(lambda:self.ops.get_job(jid)['state']=='succeeded');self.assertEqual(self.ops.get_job(jid)['result']['product'],-5535)
  self.port.unlink();self.assertEqual(self.request('GET','/api/status')[1]['connection'],'unavailable')
  failed=self.request('POST','/api/multiply',{'a':5,'b':6});self.assertEqual(failed[0],503);self.assertIsNone(failed[1]['result'])
  self.assertIsNone(self.request('GET','/api/jobs/'+jid)[1]['result']);self.connected();self.assertEqual(self.device.hellos,2)
  self.assertIsNone(self.ops.get_job(jid)['result'])
  _,second=self.request('POST','/api/multiply',{'a':-32768,'b':-1});self.wait(lambda:self.ops.get_job(second['request_id'])['state']=='succeeded');self.assertEqual(self.ops.get_job(second['request_id'])['result']['product'],32768)
 def test_client_n5_frozen_negotiation_and_n6_verifier(self):
  from n05_transport import Client as Old
  from n06_device import Client as New
  self.assertIsNot(Old.hello,New.hello)
  # Actual C endpoint exercises N6 verifier and N5 rejection independently.
  core=Native();Native.setUpClass()
  try:
   core.setUp()
   class Local(New):
    def request(self,cmd,rid,token=0,kind=0,total=0,offset=0,payload=b'',expected_status=0,vendor_timeout=8):
     core.lib.n06_compute(core.s,None);reply=decode(core.feed(encode(cmd,rid,token,kind,total,offset,bytes(payload)))[0]);assert reply['status']==expected_status;return bytearray(reply['payload'])
   c=Local('/tmp','/dev/null',self.root/'transport','0123456789ab')
   try:
    with self.assertRaisesRegex(ValueError,'N5 capabilities'):Old.hello(c)
    c.hello();self.assertEqual(c.multiply(-123,45)['product'],-5535)
    report=c.verified_keygen();self.assertTrue(report['verified']);self.assertEqual(report['private_comparison']['matched'],1632)
    self.assertNotIn('handle',json.dumps(report));self.assertNotIn('session',json.dumps(report))
   finally:c.close()
  finally:Native.tearDownClass()

if __name__=='__main__':unittest.main()

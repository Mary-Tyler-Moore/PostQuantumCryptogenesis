"""Focused actual-C HTTP/framing and loopback-relay tests. No physical USB."""
from unittest.mock import patch
import ctypes as C,http.client,json,socket,struct,subprocess,sys,tempfile,threading,time,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'host'))
from n03_link import encode,decode
from n09_http import Client,MAX_REQUEST
from n09_relay import Relay,response_parts

class Native(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.tmp=tempfile.TemporaryDirectory();p=Path(cls.tmp.name)
  (p/'helper.c').write_text('#include "n09_http.h"\nsize_t size(void){return sizeof(N09Http);}\nvoid max_count(N09Http *s){s->http_count=0xfffffffeu;}\nunsigned used(N09Http *s){return s->used;}\n')
  subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC','-I'+str(ROOT/'src/portable'),str(ROOT/'src/portable/n09_http.c'),str(ROOT/'src/portable/n03_link.c'),str(p/'helper.c'),'-o',str(p/'http.so')],check=True)
  cls.lib=C.CDLL(str(p/'http.so'));cls.lib.size.restype=C.c_size_t
  cls.lib.n09_init.argtypes=[C.c_void_p];cls.lib.n09_tick.argtypes=[C.c_void_p,C.c_uint32];cls.lib.max_count.argtypes=[C.c_void_p];cls.lib.used.argtypes=[C.c_void_p]
  cls.lib.n09_byte.argtypes=[C.c_void_p,C.c_uint8,C.c_uint32,C.c_char_p,C.c_void_p]
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def setUp(self):
  self.state=C.create_string_buffer(self.lib.size());self.lib.n09_init(self.state);self.now=12345;self.ident=1;self.token=0x12345678
  self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)))
 def feed(self,data):
  out=[]
  for byte in data:
   buf=C.create_string_buffer(40)
   if self.lib.n09_byte(self.state,byte,self.now,b'0123456789ab',buf):out.append(decode(buf.raw))
  return out
 def call(self,cmd,total=0,offset=0,payload=b'',status=0):
  self.ident+=1;self.wire=encode(cmd,self.ident,self.token,total=total,offset=offset,payload=payload);out=self.feed(self.wire)[0];self.assertEqual(out['status'],status);return out['payload']
 def exchange(self,request):
  self.call(21,total=len(request))
  for offset in range(0,len(request),16):self.call(22,total=len(request),offset=offset,payload=request[offset:offset+16])
  meta=self.call(24);length,uptime,count=struct.unpack('>HII',meta);raw=b''
  for offset in range(0,length,16):raw+=self.call(23,total=length,offset=offset)
  self.assertEqual(len(raw),length);self.assertLessEqual(length,768);return raw,uptime,count
 def test_actual_ROM_GET_and_404(self):
  for path,status in [(b'/',200),(b'/?probe=abc',200),(b'/missing',404),(b'/api/keygen',404)]:
   raw,uptime,count=self.exchange(b'GET '+path+b' HTTP/1.1\r\nHost: example.test\r\n\r\n');got,body=response_parts(raw)
   self.assertEqual(got,status);self.assertIn(b'Build: 0123456789ab',body);self.assertIn(b'Uptime VB: 12345',body);self.assertIn(str(count).encode(),body);self.assertEqual(uptime,self.now)
 def test_fragmented_and_duplicate_last_chunk(self):
  request=b'GET / HTTP/1.1\r\nHost: fragmented.test\r\n\r\n';self.call(21,total=len(request))
  self.ident+=1;wire=encode(22,self.ident,self.token,total=len(request),payload=request[:16]);self.assertEqual(self.feed(wire[:13]),[]);self.assertEqual(self.feed(wire[13:])[0]['status'],0)
  self.assertEqual(self.feed(wire)[0]['status'],0)
  for off in range(16,len(request),16):self.call(22,total=len(request),offset=off,payload=request[off:off+16])
  wire=self.wire;self.assertEqual(self.feed(wire)[0]['status'],0);self.assertEqual(struct.unpack('>HII',self.call(24))[2],1)
 def test_invalid_HTTP_and_crypto_not_exposed(self):
  for request,status in [(b'POST / HTTP/1.1\r\nHost: x\r\n\r\n',405),(b'GET / HTTP/1.1\r\n\r\n',400),(b'GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n',400),(b'GET / HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\n\r\nabc',400),(b'GET / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n',400),(b'GET / HTTP/1.1\nHost: a\n\n',400)]:
   self.assertEqual(response_parts(self.exchange(request)[0])[0],status)
  self.call(10,status=2);self.call(20,status=2)
 def test_bounds_offsets_timeout_and_session(self):
  self.call(21,total=MAX_REQUEST+1,status=1);self.call(21,total=10);self.call(22,total=10,offset=1,payload=b'a',status=6)
  self.now+=1201;self.lib.n09_tick(self.state,self.now);self.call(22,total=10,payload=b'a',status=6)
  self.assertEqual(response_parts(self.exchange(b'GET / HTTP/1.0\r\n\r\n')[0])[0],200)
  old=self.token;self.token=0x88776655;self.ident=1;self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)))
  self.assertEqual(self.feed(encode(24,2,old))[0]['status'],3);self.call(24,status=6)
 def test_maximum_headers_and_integer_output(self):
  request=b'GET / HTTP/1.1\r\nHost: x\r\nX-Padding: '+b'a'*(MAX_REQUEST-len(b'GET / HTTP/1.1\r\nHost: x\r\nX-Padding: \r\n\r\n'))+b'\r\n\r\n'
  self.now=0xffffff00;self.lib.n09_init(self.state);self.feed(encode(1,1,payload=struct.pack('>IB',self.token,16)));self.lib.max_count(self.state);raw,_,count=self.exchange(request);self.assertEqual(count,0xffffffff);self.assertIn(b'4294967040',raw);self.assertEqual(response_parts(raw)[0],200)
 def test_CRC_resync_partial_deadline(self):
  wire=encode(8,2,self.token);bad=bytearray(wire);bad[35]^=1;self.assertFalse(self.feed(bad));self.assertEqual(self.feed(b'junk'+wire)[0]['status'],0)
  self.feed(wire[:9]);self.now+=121;self.lib.n09_tick(self.state,self.now);self.assertEqual(self.lib.used(self.state),0)

class HostSession(unittest.TestCase):
 def test_idle_handshake_precedes_new_operation_without_replay(self):
  for clock,expected in [(1,0),(301,1)]:
   client=object.__new__(Client);client.session_activity=0;client.actual_build='0123456789ab';calls=[];hellos=[]
   client.hello=lambda:hellos.append(True)
   def call(cmd,**kw):
    calls.append(cmd)
    return struct.pack('>HII',1,123,1) if cmd==24 else b'x' if cmd==23 else b''
   client.call=call
   with patch('n09_http.time.monotonic',return_value=clock):raw,meta=client.exchange(b'GET /')
   self.assertEqual(len(hellos),expected);self.assertEqual(calls,[21,22,24,23]);self.assertEqual(raw,b'x')

RAW=b'HTTP/1.1 200 OK\r\nContent-Length: 4\r\nConnection: close\r\nCache-Control: no-store\r\n\r\nTEST'
class Device:
 def __init__(self):self.calls=[];self.hellos=0;self.gate=threading.Event();self.gate.set();self.closed=False
 def hello(self):self.hellos+=1
 def exchange(self,request):self.calls.append(request);self.gate.wait(2);return RAW,{'rom_build':'0123456789ab','uptime_vblanks':100,'rom_http_request':1}
 def clear(self):pass
 def close(self):self.closed=True
class HTTPRelay(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory();self.device=Device();self.server=Relay(0,lambda:self.device,Path(self.tmp.name),armed=True);self.thread=threading.Thread(target=self.server.serve_forever,daemon=True);self.thread.start()
 def tearDown(self):self.device.gate.set();self.server.shutdown();self.server.server_close();self.server.release();self.tmp.cleanup()
 def request(self,raw,parts=False):
  with socket.create_connection(self.server.server_address,timeout=4) as s:
   if parts:s.sendall(raw[:9]);time.sleep(.02);s.sendall(raw[9:])
   else:s.sendall(raw)
   reply=b''
   while True:
    chunk=s.recv(4096)
    if not chunk:break
    reply+=chunk
   return reply
 def test_exact_passthrough_and_no_raw_header_log(self):
  raw=b'GET / HTTP/1.1\r\nHost: example.test\r\nCookie: PRIVATE-CANARY\r\n\r\n';self.assertEqual(self.request(raw,True),RAW);self.assertEqual(self.device.calls,[raw]);self.assertEqual(self.device.hellos,1)
  for f in Path(self.tmp.name).rglob('*'):
   if f.is_file():self.assertNotIn(b'PRIVATE-CANARY',f.read_bytes())
 def test_offline_no_owner_and_methods(self):
  self.server.armed=False;reply=self.request(b'GET / HTTP/1.1\r\nHost: x\r\n\r\n');self.assertTrue(reply.startswith(b'HTTP/1.1 503'));self.assertEqual(self.device.hellos,0)
  self.assertTrue(self.request(b'POST /api/keygen HTTP/1.1\r\nHost: x\r\n\r\n').startswith(b'HTTP/1.1 405'))
 def test_busy_and_bounds(self):
  self.server.owner.acquire()
  try:self.assertTrue(self.request(b'GET / HTTP/1.1\r\nHost: x\r\n\r\n').startswith(b'HTTP/1.1 503'))
  finally:self.server.owner.release()
  self.assertTrue(self.request(b'GET / HTTP/1.1\r\nX: '+b'a'*MAX_REQUEST).startswith(b'HTTP/1.1 431'))
 def test_invalid_ROM_lengths_fail_closed(self):
  with self.assertRaises(ValueError):response_parts(RAW+b'!')
  self.device.exchange=lambda request:(RAW+b'!',{});self.assertTrue(self.request(b'GET / HTTP/1.1\r\nHost: x\r\n\r\n').startswith(b'HTTP/1.1 503'))
if __name__=='__main__':unittest.main()

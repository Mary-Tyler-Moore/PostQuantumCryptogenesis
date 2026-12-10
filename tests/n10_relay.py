"""Geometry worker and real loopback HTTP routes, with an explicit test device."""
import json
from pathlib import Path
import struct
import sys
import tempfile
import threading
import time
from types import SimpleNamespace
import unittest
import urllib.request
from urllib.error import HTTPError
from unittest.mock import patch
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'host'))
from n10_server import Hub,Server,pose
class Device:
 def __init__(self):self.angle=0;self.generation=0;self.calls=[];self.failed=False;self.closed=False
 def hello(self):pass
 def bulk(self,cmd,payload):
  if self.failed:raise RuntimeError('disconnected')
  self.calls.append((cmd,payload));advance,plane=payload
  self.angle=(self.angle+8*advance)%256;self.generation+=1
  return struct.pack('>32hHHIII',*([128,64]*16),self.angle,plane,100,self.generation,0)
 def close(self):self.closed=True
class Relay(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory();self.device=Device()
  self.hub=Hub(SimpleNamespace(build='0123456789ab',armed=True,output=Path(self.tmp.name)),lambda:self.device)
  self.server=Server(('127.0.0.1',0),self.hub);self.hub.worker.start()
  self.thread=threading.Thread(target=self.server.serve_forever);self.thread.start()
  self.url='http://127.0.0.1:'+str(self.server.server_port)
  self.wait(lambda:self.hub.view()['online'])
 def tearDown(self):
  self.server.shutdown();self.server.server_close();self.thread.join();self.hub.stop.set();self.hub.worker.join(4);self.tmp.cleanup()
 def wait(self,predicate):
  end=time.monotonic()+3
  while time.monotonic()<end:
   if predicate():return
   time.sleep(.01)
  self.fail('worker deadline')
 def request(self,path,body=None,headers=None):
  raw=None if body is None else json.dumps(body).encode()
  r=urllib.request.Request(self.url+path,data=raw,headers={'Content-Type':'application/json',**(headers or {})})
  try:
   with urllib.request.urlopen(r,timeout=3) as reply:return reply.status,reply.read()
  except HTTPError as e:return e.code,e.read()
 def test_direct_rotate_plane_pause_and_disconnect(self):
  status,raw=self.request('/api/rotate',{'advance':True,'plane':0});self.assertEqual(status,200);self.assertEqual(json.loads(raw)['pose']['angle'],8)
  status,raw=self.request('/api/rotate',{'advance':False,'plane':1});self.assertEqual(status,200);self.assertEqual(json.loads(raw)['pose']['angle'],8);self.assertEqual(json.loads(raw)['pose']['plane'],1)
  time.sleep(1.1);self.assertEqual(self.hub.view()['pose']['angle'],8)
  self.assertTrue(all(cmd==31 for cmd,payload in self.device.calls))
  self.device.failed=True;self.wait(lambda:not self.hub.view()['online'])
  self.assertIsNone(self.hub.view()['pose']);self.assertEqual(self.request('/api/rotate',{'advance':True,'plane':0})[0],503)
 def test_routes_and_bounds(self):
  for path in ['/','/tesseract','/geometry.js','/geometry.css']:self.assertEqual(self.request(path)[0],200)
  for path in ['/api/input','/api/keygen','/missing']:self.assertEqual(self.request(path)[0],404)
  for body in [{'advance':True,'plane':2},{'advance':1,'plane':0},{'advance':True,'plane':False},[]]:self.assertEqual(self.request('/api/rotate',body)[0],400)
  self.assertEqual(self.request('/api/rotate',{'advance':True,'plane':0},{'Origin':'http://other.test'})[0],400)
 def test_public_https_origin_and_no_diagnostics(self):
  self.hub.args.public_origin='https://www.postquantumcryptogenesis.com'
  good={'Host':'www.postquantumcryptogenesis.com','Origin':self.hub.args.public_origin}
  self.assertEqual(self.request('/tesseract',headers={'Host':'www.postquantumcryptogenesis.com'})[0],200)
  self.assertEqual(self.request('/api/rotate',{'advance':False,'plane':0},good)[0],200)
  for origin in ['http://www.postquantumcryptogenesis.com','https://other.test','https://www.postquantumcryptogenesis.com.evil.test']:
   self.assertEqual(self.request('/api/rotate',{'advance':True,'plane':0},{**good,'Origin':origin})[0],400)
  self.assertEqual(self.request('/api/rotate',{'advance':True,'plane':0},{'Host':'www.postquantumcryptogenesis.com'})[0],400)
  for path in ['/api/measurements','/api/keygen','/api/reset','/genesis']:
   self.assertEqual(self.request(path,headers=good)[0],404)
 def test_overlapping_control_is_busy_without_queue(self):
  from n10_server import Busy
  entered=threading.Event();release=threading.Event();original=self.device.bulk
  def delayed(command,payload):
   entered.set();release.wait(2);return original(command,payload)
  self.device.bulk=delayed
  worker=threading.Thread(target=lambda:self.hub.rotate(True,0));worker.start()
  self.assertTrue(entered.wait(1))
  try:
   with self.assertRaises(Busy):self.hub.rotate(True,0)
  finally:release.set();worker.join(2)
 def test_bad_pose_length_and_reserved(self):
  for raw in [bytes(64),bytes(79),bytes(79)+b'\1']:
   with self.assertRaises(ValueError):pose(raw)
class BulkTransport(unittest.TestCase):
 @patch('n03_link.fcntl.flock')
 def test_five_frame_binding_crc_and_no_retry(self,lock):
  from n10_transport import Client
  with tempfile.TemporaryDirectory() as temporary:
   root=Path(temporary);vendor=root/'vendor';vendor.mkdir()
   script=r"""import sys
from pathlib import Path
sys.path.insert(0,HOST)
from n03_link import encode,decode
args=sys.argv;root=Path(__file__).parent
wire=Path(args[args.index('fifowr')+2]).read_bytes();request=decode(wire)
with (root/'calls').open('a') as f:f.write('called\n')
fault=(root/'fault').read_text();reply=b''
for i in range(5):
 frame=encode(31,request['id'],request['session'],total=80,offset=i*16+(1 if fault=='offset' and i==2 else 0),payload=bytes(range(i*16,i*16+16)),message_type=2)
 if fault=='crc' and i==3:frame=frame[:-1]+bytes([frame[-1]^1])
 reply+=frame
if fault=='length':reply+=b'!'
Path(args[-1]).write_bytes(reply)
""".replace('HOST',repr(str(ROOT/'host')))
   (vendor/'edlink.py').write_text(script)
   client=Client(vendor,'/dev/null',root/'logs','0123456789ab')
   try:
    (vendor/'fault').write_text('none');self.assertEqual(client.bulk(31,b'\0\0'),bytes(range(80)))
    for fault in ['offset','crc','length']:
     (vendor/'fault').write_text(fault)
     with self.assertRaises((RuntimeError,ValueError)):client.bulk(31,b'\1\0')
    self.assertEqual(len((vendor/'calls').read_text().splitlines()),4)
   finally:client.close()
if __name__=='__main__':unittest.main()

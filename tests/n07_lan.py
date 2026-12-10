"""N7 focused HTTP binding/authority checks. No physical device or ROM needed."""
import http.client
import json
from pathlib import Path
import sys
import threading
import unittest
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'host'))
from n06_server import Server,bind_address,Unavailable

class Offline:
 def snapshot(self):return {'connection':'unavailable','backend':'genesis'}
 def submit(self,*args):raise Unavailable()

class Binding(unittest.TestCase):
 def request(self,server,method='GET',host=None,origin=None):
  headers={'Host':host or server.authority,'Content-Type':'application/json'}
  if origin is not None:headers['Origin']=origin
  connection=http.client.HTTPConnection(*server.server_address,timeout=3)
  connection.request(method,'/api/status' if method=='GET' else '/api/multiply',None if method=='GET' else '{"a":37,"b":-19}',headers)
  response=connection.getresponse();status=response.status;body=json.loads(response.read());connection.close();return status,body
 def exercise(self,bind=None):
  server=Server(0,Offline(),**({} if bind is None else {'bind':bind}));thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
  try:
   expected=bind or '127.0.0.1'
   self.assertEqual(server.server_address[0],expected)
   self.assertEqual(server.authority,f'{expected}:{server.server_port}')
   self.assertNotEqual(server.server_port,0)
   self.assertEqual(server.origin,'http://'+server.authority)
   self.assertEqual(self.request(server)[0],200)
   self.assertEqual(self.request(server,'POST',origin=server.origin)[0],503)
   for host in ['unrelated.example:8080',f'{expected}:{server.server_port+1}']:
    self.assertEqual(self.request(server,host=host)[0],403)
    self.assertEqual(self.request(server,'POST',host=host,origin=server.origin)[0],403)
   for origin in [None,'null','http://unrelated.example:8080','https://'+server.authority]:
    self.assertEqual(self.request(server,'POST',origin=origin)[0],403)
   other=f'127.0.0.2:{server.server_port}' if expected=='127.0.0.1' else f'127.0.0.1:{server.server_port}'
   self.assertEqual(self.request(server,host=other)[0],403)
   self.assertEqual(self.request(server,'POST',origin='http://'+other)[0],403)
  finally:server.shutdown();server.server_close();thread.join()
 def test_default_loopback(self):self.exercise()
 def test_explicit_selected_address(self):self.exercise('127.0.0.2')
 def test_literal_lan_authority_uses_actual_port(self):
  def bound(server,address,handler):server.server_address=(address[0],49152);server.server_port=49152
  with patch('n06_server.ThreadingHTTPServer.__init__',bound):
   server=Server(0,Offline(),bind='192.0.2.10')
   self.assertEqual(server.authority,'192.0.2.10:49152');self.assertEqual(server.origin,'http://192.0.2.10:49152')
 def test_reject_wildcards_names_ipv6_and_invalid_addresses(self):
  for value in ['0.0.0.0','255.255.255.255','224.0.0.1','localhost','::1','192.0.2.999','192.0.2.10:8080','192.0.2.10/path','192.000.2.10']:
   with self.subTest(value=value),self.assertRaises(ValueError):bind_address(value)
  self.assertEqual(bind_address('192.0.2.10'),'192.0.2.10')

if __name__=='__main__':unittest.main()

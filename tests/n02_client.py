import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest
s=importlib.util.spec_from_file_location('client',Path(__file__).resolve().parents[1]/'host/n02_cli.py')
c=importlib.util.module_from_spec(s);s.loader.exec_module(c)
class Client(unittest.TestCase):
 def test_exact_binary(self):
  b=b'N2\x02\x00\x03'+struct.pack('>II',7,100)+b'\x00\x80\xff'
  self.assertEqual(c.verify(b,2,b'\x00\x80\xff')['counter'],7)
  for bad in (b[:-1],b+b'\x00',b[:13]+b'\x00\x80\x00',b''):
   with self.assertRaises(ValueError):c.verify(bad,2,b'\x00\x80\xff')
 def test_signed(self):
  self.assertEqual(c.request(6,struct.pack('>hh',-32768,-1)).hex(),'4e3206048000ffff')
 def test_timeout_evidence(self):
  import sys
  with tempfile.TemporaryDirectory() as d:
   with self.assertRaises(RuntimeError):c.invoke([sys.executable,'-c','import time;time.sleep(2)'],Path(d),'slow',0.05)
   self.assertIn('timeout',(Path(d)/'slow.json').read_text())
 def test_vendor_zero_exit_error(self):
  import sys
  with tempfile.TemporaryDirectory() as d:
   with self.assertRaises(RuntimeError):
    c.invoke([sys.executable,'-c','import sys;sys.stderr.write("ERROR: usb rd timeout")'],Path(d),'rx',1)
 def test_cli_fresh_files(self):
  import subprocess,sys,json
  with tempfile.TemporaryDirectory() as tmp:
   root=Path(tmp); vendor=root/'vendor';vendor.mkdir()
   (vendor/'edlink.py').write_text("""import sys,struct
from pathlib import Path
args=sys.argv[1:]; state=Path(__file__).with_name('state.bin')
path=Path(args[args.index('--file')+1])
if 'fifowr' in args:state.write_bytes(path.read_bytes())
if 'usbrd' in args:
 path=Path(args[args.index('usbrd')+1:][args[args.index('usbrd')+1:].index('--file')+1])
 b=state.read_bytes(); payload=b[4:]
 # emulate exact echo only, independent response construction
 path.write_bytes(bytes.fromhex('4e320200')+bytes([len(payload)])+struct.pack('>II',1,100)+payload)
""")
   base=[sys.executable,str(Path(c.__file__)),'--vendor',str(vendor),'--port','/dev/null',
         '--output',str(root/'runs'),'--build','0123456789ab','echo']
   for _ in range(2):
    result=subprocess.run(base,capture_output=True,timeout=5)
    self.assertEqual(result.returncode,0,result.stdout+result.stderr)
   reports=list((root/'runs').glob('*/result.json'))
   self.assertEqual(len(reports),2)
   self.assertTrue(all(json.loads(r.read_text())['result']=='PASS' for r in reports))
   # New invocation must fail if receiver does not create its fresh response;
   # both old successful response files remain present.
   (vendor/'edlink.py').write_text('pass\n')
   result=subprocess.run(base,capture_output=True,timeout=5)
   self.assertNotEqual(result.returncode,0)
   self.assertEqual(len(list((root/'runs').glob('*/response.bin'))),2)
if __name__=='__main__':unittest.main()

"""Independent golden/behavior tests for host and actual portable C codecs."""
import ctypes
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'host'))
import n03_link as h


class Link(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.tmp=tempfile.TemporaryDirectory(); out=Path(cls.tmp.name)
  helper=out/'helper.c'
  helper.write_text('#include "n03_link.h"\nsize_t test_size(void){return sizeof(N03Link);}\nuint32_t test_field(N03Link *s,int i){switch(i){case 0:return s->completed;case 1:return s->cursor;case 2:return s->ready;case 3:return s->active;case 4:return s->errors;case 5:return s->used;default:return 0;}}\n')
  subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC','-I'+str(ROOT/'src/portable'),str(ROOT/'src/portable/n03_link.c'),str(ROOT/'src/platform/everdrive_link.c'),str(helper),'-o',str(out/'link.so')],check=True)
  cls.lib=ctypes.CDLL(str(out/'link.so'));cls.lib.test_size.restype=ctypes.c_size_t
  cls.lib.n03_init.argtypes=[ctypes.c_void_p];cls.lib.n03_tick.argtypes=[ctypes.c_void_p,ctypes.c_uint32]
  cls.lib.n03_byte.argtypes=[ctypes.c_void_p,ctypes.c_uint8,ctypes.c_uint32,ctypes.c_char_p,ctypes.c_void_p]
  cls.lib.test_field.argtypes=[ctypes.c_void_p,ctypes.c_int];cls.lib.test_field.restype=ctypes.c_uint32
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def setUp(self):
  self.state=ctypes.create_string_buffer(self.lib.test_size());self.lib.n03_init(self.state)
  self.now=1;self.id=1;self.token=0x11223344
 def feed(self,data):
  replies=[]
  for byte in data:
   out=ctypes.create_string_buffer(40)
   if self.lib.n03_byte(self.state,byte,self.now,b'0123456789ab',out):replies.append(out.raw)
  return replies
 def hello(self,offer=16):
  return h.decode(self.feed(h.encode(1,1,payload=struct.pack('>IB',self.token,offer)))[0])
 def call(self,cmd,kind=0,total=0,offset=0,payload=b'',status=0):
  self.id+=1;r=h.decode(self.feed(h.encode(cmd,self.id,self.token,kind,total,offset,payload))[0]);self.assertEqual(r['status'],status);return r
 def test_host_transport_fragment_and_wrong_id(self):
  with tempfile.TemporaryDirectory() as d:
   folder=Path(d);vendor=folder/'vendor';vendor.mkdir()
   (vendor/'edlink.py').write_text("""import sys,binascii
from pathlib import Path
args=sys.argv;root=Path(__file__).parent;state=root/'pending.bin'
index=args.index('fifowr');tx=Path(args[index+2]).read_bytes()
b=(state.read_bytes() if state.exists() else b'')+tx
if len(b)<40:state.write_bytes(b)
else:
 if state.exists():state.unlink()
 reply=bytearray(b[-40:]);reply[3]=2
 if (root/'wrong-id').exists():reply[9]^=1
 reply[-2:]=binascii.crc_hqx(reply[:38],65535).to_bytes(2,'big')
 if 'usbrd' in args:
  i=args.index('usbrd');path=Path(args[i+args[i:].index('--file')+1]);path.write_bytes(reply)
""")
   c=h.Client(vendor,'/dev/null',folder/'out','0123456789ab')
   try:
    wire=h.encode(9,1,0x1234,payload=b'\0\x80\xff')
    self.assertEqual(c.transaction(wire,prefix=17,pause=.001)['payload'],b'\0\x80\xff')
    (vendor/'wrong-id').touch()
    with self.assertRaisesRegex(ValueError,'wrong reply ID'):c.transaction(wire)
    self.assertEqual(len(list((folder/'out').glob('attempt-*/response.bin'))),2)
   finally:c.close()
 def test_adapter_oversize_observable(self):
  self.lib.everdrive_usb_write.argtypes=[ctypes.c_void_p,ctypes.c_uint16]
  self.assertEqual(self.lib.everdrive_usb_write(None,42),0)
 def test_goldens(self):
  self.lib.n03_crc.argtypes=[ctypes.c_void_p,ctypes.c_size_t];self.lib.n03_crc.restype=ctypes.c_uint16
  self.assertEqual(self.lib.n03_crc(b'123456789',9),0x29b1)
  frames=json.loads((ROOT/'tests/n03_golden.json').read_text())['frames']
  self.assertEqual(h.encode(1,1,payload=bytes.fromhex('1122334410')).hex(),frames[0]['hex'])
  self.assertEqual(h.encode(9,2,0x11223344,payload=bytes.fromhex('0080ff'),message_type=2).hex(),frames[1]['hex'])
  self.assertEqual(self.hello()['payload'],bytes.fromhex('1003fe0660'))
  r=self.call(9,payload=bytes.fromhex('0080ff'))
  self.assertEqual(h.encode(**dict(command=r['command'],request_id=r['id'],session=r['session'],payload=r['payload'],message_type=2)).hex(),frames[1]['hex'])
 def test_fragment_back_to_back(self):
  wire=h.encode(1,1,payload=bytes.fromhex('1122334410'))
  self.assertEqual(self.feed(wire[:17]),[]);self.assertEqual(len(self.feed(wire[17:])),1)
  data=h.encode(9,2,self.token,payload=b'\x00\xff')+h.encode(9,3,self.token,payload=b'z')
  self.assertEqual([h.decode(x)['payload'] for x in self.feed(data)],[b'\x00\xff',b'z'])
  d=h.Decoder();self.assertEqual(d.feed(data[:10],0),[])
  self.assertEqual(len(d.feed(data[10:],.1)),2)
 def test_crc_truncation_resync(self):
  wire=h.encode(1,1,payload=bytes.fromhex('1122334410'));bad=bytearray(wire);bad[25]^=1
  self.assertEqual(self.feed(bad),[])
  self.assertEqual(len(self.feed(b'garbage'+wire)),1)
  self.feed(wire[:18]);self.now=122;self.lib.n03_tick(self.state,self.now);self.assertEqual(self.lib.test_field(self.state,5),0)
  self.assertEqual(len(self.feed(h.encode(9,2,self.token))),1)
  d=h.Decoder();self.assertEqual(d.feed(bytes(bad)+wire[:15],0),[])
  self.assertEqual(len(d.feed(wire,3)),1)
  for invalid in (wire[:-1],wire+b'\0',bytes(bad)):
   with self.assertRaises(ValueError):h.decode(invalid)
 def test_unsupported_ids_stale(self):
  self.hello()
  for wire,status in [(h.encode(9,2,self.token,version=2),2),(h.encode(9,99,self.token),4),(h.encode(9,2,88),3)]:
   self.assertEqual(h.decode(self.feed(wire)[0])['status'],status)
  self.assertEqual(self.call(9)['status'],0)
 def test_duplicate_and_altered_retry(self):
  self.hello();self.call(2,2,32)
  wire=h.encode(3,3,self.token,2,32,0,bytes(range(16)))
  a=self.feed(wire)[0];count=self.lib.test_field(self.state,0)
  self.assertEqual(self.feed(wire)[0],a);self.assertEqual(self.lib.test_field(self.state,0),count)
  self.assertEqual(self.lib.test_field(self.state,1),16)
  changed=h.encode(3,3,self.token,2,32,0,bytes(range(1,17)))
  self.assertEqual(h.decode(self.feed(changed)[0])['status'],4)
 def test_object_validation_before_copy(self):
  self.hello(8)
  self.call(2,2,1633,status=1);self.call(2,2,0,status=1);self.call(2,2,32)
  self.call(5,2,32,status=5)
  self.call(3,3,32,0,bytes(range(8)),status=6)
  self.call(3,2,31,0,bytes(range(8)),status=6)
  self.call(3,2,32,1,bytes(range(8)),status=6)
  self.call(3,2,32,0,bytes(range(9)),status=6)
  self.call(3,2,32,0,b'wrong',status=7)
  self.assertEqual(self.lib.test_field(self.state,1),0)
  self.call(3,2,32,0,bytes(range(8)));self.call(3,2,32,0,bytes(range(8)),status=6)
  self.call(4,2,32,8,status=6);self.assertEqual(self.lib.test_field(self.state,2),0)
 def test_objects_both_directions(self):
  self.hello()
  for kind,length in [(1,32),(2,768),(3,800),(4,1632),(2,15),(2,16),(2,17)]:
   expected=h.pattern(kind,length);self.call(2,kind,length)
   for off in range(0,length,16):self.call(3,kind,length,off,expected[off:off+16])
   self.assertEqual(self.lib.test_field(self.state,2),0)
   self.call(4,kind,length,length);self.assertEqual(self.lib.test_field(self.state,2),1)
   self.call(5,kind,length);received=b''
   for off in range(0,length,16):received+=self.call(6,kind,length,off)['payload']
   h.compare(received,expected);self.assertEqual(self.lib.test_field(self.state,2),1)
 def test_operation_session_expiry_restart(self):
  self.hello();self.call(2,2,32);self.now=18001;self.lib.n03_tick(self.state,self.now)
  self.assertEqual(self.lib.test_field(self.state,3),0);self.call(3,2,32,0,bytes(range(16)),status=8)
  old=self.token;self.token=0x99887766;self.id=1;self.hello()
  self.assertEqual(h.decode(self.feed(h.encode(3,2,old,2,32,0,bytes(range(16))))[0])['status'],3)
  self.now=54002;self.lib.n03_tick(self.state,self.now)
  self.assertEqual(h.decode(self.feed(h.encode(9,2,self.token))[0])['status'],3)
  self.lib.n03_init(self.state)
  self.assertEqual(h.decode(self.feed(h.encode(9,2,self.token))[0])['status'],3)
 def test_padding_lengths_compare(self):
  self.hello();b=bytearray(h.encode(9,2,self.token));b[15]=17;b[-2:]=struct.pack('>H',h.binascii.crc_hqx(b[:38],65535))
  self.assertEqual(h.decode(self.feed(b)[0])['status'],1)
  with self.assertRaisesRegex(ValueError,'first differing offset 1'):h.compare(b'aa',b'ab')
  with self.assertRaisesRegex(ValueError,'first differing offset 1'):h.compare(b'a',b'ab')
 def test_long_noise_bounded(self):
  self.feed(b'\xff'*9000);self.assertLessEqual(self.lib.test_field(self.state,5),39)
  self.assertEqual(self.hello()['status'],0)

if __name__=='__main__':unittest.main()

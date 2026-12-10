"""Optional full host harness regression with explicitly supplied pinned oracle.
Exercises the same portable ROM code via ctypes; this is not USB evidence.
"""
import argparse,importlib.util,json,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'host'))
from n03_link import encode,decode
from n05_transport import Client
from n05_crypto import Reference
from n05_evidence import SecretAudit
from n05_interop import exchange,negatives
p=argparse.ArgumentParser();p.add_argument('--reference',type=Path,required=True);a=p.parse_args()
spec=importlib.util.spec_from_file_location('n05_test_core',ROOT/'tests/n05_interop.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
m.Native.setUpClass()
try:
 with tempfile.TemporaryDirectory() as tmp:
  core=m.Native();core.setUp()
  class Local(Client):
   def request(self,cmd,rid,token=0,kind=0,total=0,offset=0,payload=b'',expected_status=0,vendor_timeout=8):
    core.lib.n05_compute(core.s,None)
    reply=decode(core.feed(encode(cmd,rid,token,kind,total,offset,bytes(payload)))[0])
    assert reply['status']==expected_status,(cmd,reply['status'],expected_status)
    self.log(dict(event='HOST_TRANSACTION',command=cmd,id=rid,kind=kind,status=reply['status'],backend='host ctypes, not USB'))
    return bytearray(reply['payload'])
  out=Path(tmp);c=Local('/tmp','/dev/null',out,'0123456789ab');ref=Reference(a.reference.resolve());guard=SecretAudit()
  try:
   for owner,fresh in [('genesis',False),('debian',False),('genesis',True),('debian',True)]:exchange(c,ref,owner,fresh,guard,out,last=(owner=='debian' and fresh))
   negatives(c,guard);c.clear();result=guard.scan(out)
   # Deliberately leak a disposable test canary, proving the scanner fails closed.
   canary=bytearray(b'N5-audit-canary!N5-audit-canary!00');guard.remember(canary)
   try:guard.inspect(bytes(canary))
   except RuntimeError:pass
   else:raise AssertionError('audit accepted raw canary')
   try:guard.inspect(canary.hex().upper().encode())
   except RuntimeError:pass
   else:raise AssertionError('audit accepted hex canary')
   print(json.dumps(dict(result='PASS',backend='portable host C + pinned independent reference, not USB',exchanges=4,message_demo=True,negative_checks=True,secret_scan=result,scanner_injected_leak_rejected=True)))
  finally:c.close()
finally:m.Native.tearDownClass()

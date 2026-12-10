"""Single-owner physical lab transport. No operation retry, no payload logging."""
import os,subprocess,time,secrets,struct
from n10_transport import Client as Base
from n03_link import encode,decode
class Client(Base):
 def hello(self):
  token=secrets.randbits(32) or 1
  reply=self.request(1,1,payload=struct.pack('>IB',token,16))
  if struct.unpack('>BHH',reply)!=(16,0xc801,1536):raise ValueError('lab capabilities')
  self.token=token;self.request_id=1;self.last_request=None
  self.actual_build=self.call(8).decode('ascii')
  if self.actual_build!=self.build:raise ValueError('lab build mismatch')
  self.gallery_supported=self.wireframe_supported=self.pattern_supported=True
 def bulk(self,cmd,payload):
  if cmd not in (50,51,52,53):return super().bulk(cmd,payload)
  frames=struct.unpack('>H',payload)[0]//16 if cmd==52 else 1
  if not 1<=frames<=68:raise ValueError('lab bulk bound')
  self.request_id+=1;fds=[];started=time.monotonic()
  try:
   for _ in range(2):fds.append(os.memfd_create('lab-wire',os.MFD_CLOEXEC))
   os.write(fds[0],encode(cmd,self.request_id,self.token,payload=payload))
   paths=[f'/proc/{os.getpid()}/fd/{f}' for f in fds]
   args=['mono',str(self.vendor/'edlink.exe'),'.link','--port',self.port,'fifowr','--file',paths[0],'usbrd','--len',str(frames*40),'--tout','60000','--file',paths[1]]
   proc=subprocess.run(args,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,timeout=80)
   if proc.returncode or b'ERROR:' in proc.stderr:raise RuntimeError('USB transaction failed')
   raw=os.pread(fds[1],frames*40+1,0)
   if len(raw)!=frames*40:raise RuntimeError('USB length')
   result=bytearray()
   for i in range(frames):
    f=decode(raw[i*40:(i+1)*40])
    if (f['type'],f['command'],f['status'],f['id'],f['session'],f['total'],f['offset'],len(f['payload']))!=(2,cmd,0,self.request_id,self.token,frames*16 if cmd==52 else 0,i*16,16):raise RuntimeError('USB binding/status')
    result.extend(f['payload'])
   self.log({'event':'LAB_COMMAND','command':cmd,'seconds':time.monotonic()-started,'output_length':len(result),'result':'PASS'})
   return bytes(result)
  finally:
   for f in fds:os.close(f)

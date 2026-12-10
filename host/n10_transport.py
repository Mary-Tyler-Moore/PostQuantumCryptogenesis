"""Geometry profile. One USB owner, bounded 40-byte frames, one bulk request.
The adapter sends one response frame per VBlank. No operation is retried.
"""
import os,secrets,signal,struct,subprocess,sys,time,shutil
from n03_link import encode,decode,Client as FrameClient
from n09_http import Client as Http
class Client(Http):
 def log(self,row):
  allowed={'event','command','id','kind','total','offset','input_length','result','status','output_length','seconds','error_category','advance','plane','process_seconds','launcher'}
  FrameClient.log(self,{k:v for k,v in row.items() if k in allowed})
 def hello(self):
  fresh=secrets.randbits(32) or 1
  reply=self.request(1,1,payload=struct.pack('>IB',fresh,16))
  version,capabilities,maximum=struct.unpack('>BHH',reply)
  if (version,maximum)!=(16,1536) or capabilities not in (0xc401,0xc501,0xc601,0xc701):raise ValueError('geometry capabilities')
  self.gallery_supported=capabilities in (0xc501,0xc601,0xc701)
  self.wireframe_supported=capabilities in (0xc601,0xc701)
  self.pattern_supported=capabilities==0xc701
  self.token=fresh;self.request_id=1;self.last_request=None
  self.actual_build=self.call(8).decode('ascii')
  if self.actual_build!=self.build:raise ValueError('geometry build mismatch')
  self.session_activity=time.monotonic()
 def heartbeat(self):
  # Keep the same idle health cadence without selecting tesseract on the CRT.
  if self.call(8).decode('ascii')!=self.build:raise ValueError('build changed')
 def bulk(self,command,payload):
  frames={31:5,33:1,34:5,37:1,40:1}.get(command)
  if command==32:frames={1:41,2:30,3:7}.get(payload[0])
  if command in (35,36):frames=({4:15,5:41} if command==35 else {4:8,5:17}).get(payload[0])
  if command==41:
   length=struct.unpack('>H',payload)[0]
   if not 32<=length<=5120 or length%16:raise ValueError('pattern length')
   frames=length//16
  if frames is None:raise ValueError('bulk command')
  self.request_id+=1
  raw=encode(command,self.request_id,self.token,payload=payload);fds=[];start=time.monotonic()
  try:
   for _ in range(2):fds.append(os.memfd_create('geometry-usb',os.MFD_CLOEXEC))
   os.write(fds[0],raw);paths=[f'/proc/{os.getpid()}/fd/{f}' for f in fds]
   # Bypass only the Python launcher when the same installed executable is available.
   # Framing, one operation per process, deadlines and validation stay identical.
   direct=(self.vendor/'edlink.exe').is_file() and shutil.which('mono')
   launcher=['mono',str(self.vendor/'edlink.exe')] if direct else [sys.executable,str(self.vendor/'edlink.py')]
   args=[*launcher,'.link','--port',self.port,'fifowr','--file',paths[0],'usbrd','--len',str(40*frames),'--tout','16000' if command==41 else '8000','--file',paths[1]]
   process_started=time.monotonic()
   with subprocess.Popen(args,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,start_new_session=True) as process:
    try:_,diagnostic=process.communicate(timeout=20 if command==41 else 12)
    except subprocess.TimeoutExpired:
     os.killpg(process.pid,signal.SIGKILL);process.communicate();raise RuntimeError('vendor timeout') from None
    if process.returncode or b'ERROR:' in diagnostic:raise RuntimeError('vendor failed')
   process_seconds=time.monotonic()-process_started
   if os.fstat(fds[1]).st_size!=frames*40:raise RuntimeError('bulk length')
   reply=os.pread(fds[1],frames*40,0);result=bytearray()
   for i in range(frames):
    f=decode(reply[i*40:(i+1)*40])
    if (f['version'],f['type'],f['command'],f['status'],f['id'],f['session'],f['kind'],f['total'],f['offset'],len(f['payload']))!=(1,2,command,0,self.request_id,self.token,0,0 if command in (33,37,40) else frames*16,i*16,16):raise RuntimeError('bulk binding')
    result.extend(f['payload'])
   self.session_activity=time.monotonic();self.log({'event':'PATTERN_DATA' if command==41 else 'PATTERN_COMMAND' if command==40 else 'SCENE_SELECT' if command==37 else 'WIREFRAME_LOAD' if command==35 else 'WIREFRAME_POSE' if command==36 else 'GALLERY_LOAD' if command==32 else 'GALLERY_STEP' if command==33 else 'GEOMETRY_BULK','command':command,'seconds':time.monotonic()-start,'output_length':len(result),'advance':bool(payload[0]) if command in (31,33) else bool(payload[1]) if command==36 else command==34,'plane':payload[1] if command==31 else payload[0] if command==34 else payload[-1] if command in (35,36) else None,'process_seconds':process_seconds,'launcher':'mono' if direct else 'python-wrapper'})
   return bytes(result)
  finally:
   for fd in fds:os.close(fd)

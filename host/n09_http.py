"""Only HTTP byte transport to the opt-in N9 ROM. No N6/crypto service routes."""
import secrets,struct,time
from n05_transport import Client as Transport

MAX_REQUEST=1536
MAX_RESPONSE=768
class Client(Transport):
 def log(self,row):
  allowed={'event','command','id','kind','total','offset','input_length','result','status','output_length','seconds','error_category'}
  super().log({k:v for k,v in row.items() if k in allowed})
 def hello(self):
  fresh=secrets.randbits(32) or 1
  while fresh==self.token:fresh=secrets.randbits(32) or 1
  reply=self.request(1,1,payload=struct.pack('>IB',fresh,16))
  if struct.unpack('>BHH',reply)!=(16,0x8001,MAX_REQUEST):raise ValueError('N9 read-only capabilities mismatch')
  self.token=fresh;self.request_id=1;self.last_request=None
  self.actual_build=self.call(8).decode('ascii')
  if self.actual_build!=self.build:raise ValueError('N9 build mismatch')
  self.session_activity=time.monotonic()
 def clear(self):self.call(7)
 def exchange(self,request):
  if not 0<len(request)<=MAX_REQUEST:raise ValueError('HTTP request bound')
  # Renew only before beginning a new HTTP operation, below the ROM's
  # 600-second session expiry. Never replay an uncertain operation.
  if time.monotonic()-self.session_activity>=300:self.hello()
  end=time.monotonic()+40
  def call(*args,**kwargs):
   if time.monotonic()>=end:raise TimeoutError('HTTP USB operation deadline')
   return self.call(*args,**kwargs)
  call(21,total=len(request))
  for offset in range(0,len(request),16):call(22,total=len(request),offset=offset,payload=request[offset:offset+16])
  meta=call(24)
  if len(meta)!=10:raise ValueError('HTTP metadata length')
  length,uptime,count=struct.unpack('>HII',meta)
  if not 0<length<=MAX_RESPONSE:raise ValueError('HTTP response bound')
  raw=bytearray()
  for offset in range(0,length,16):
   part=call(23,total=length,offset=offset)
   if len(part)!=min(16,length-offset):raise ValueError('HTTP response chunk length')
   raw.extend(part)
  if len(raw)!=length:raise ValueError('HTTP response length')
  self.session_activity=time.monotonic()
  return bytes(raw),{'rom_build':self.actual_build,'uptime_vblanks':uptime,'rom_http_request':count}

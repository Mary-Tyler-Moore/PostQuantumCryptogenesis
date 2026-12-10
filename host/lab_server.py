#!/usr/bin/env python3
"""Physical multi-visitor lab. Cache reads never submit hardware work."""
import argparse,collections,hashlib,json,os,re,signal,sqlite3,struct,threading,time,uuid
from pathlib import Path
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from http.cookies import SimpleCookie
from urllib.parse import urlsplit,parse_qs
from n10_server import Hub as ProtocolHub
from lab_transport import Client

PAGES=(0,6,4,5,2,7,8,9,10,11,12,13,14)
GRAPHICS=tuple(s for s in PAGES if s not in (7,8,9))
def starting_params(scene):
 if scene in (0,4,5):return dict(step=0,plane=0)
 if scene==2:return dict(edges=1)
 if scene==6:return dict(mode=0,shift=0,size=8,seed=0,edges=1)
 return {}
class Error(Exception):
 def __init__(self,status,message):self.status=status;self.message=message

def lab_result(raw):
 if len(raw)<64 or raw[0]!=1 or int.from_bytes(raw[4:6],'big')!=len(raw):raise ValueError('lab snapshot')
 u16=lambda n:int.from_bytes(raw[n:n+2],'big')
 signed=lambda n:int.from_bytes(raw[n:n+2],'big',signed=True)
 d=dict(scene=raw[1],stage=raw[2],reused=bool(raw[3]),generation=int.from_bytes(raw[8:12],'big'),native_vb=int.from_bytes(raw[12:16],'big'))
 if d['scene']==7:d.update(fixture='KEM-ACVP-1-1',matches=u16(6),enc_fingerprint=raw[24:32].hex().upper(),dec_fingerprint=raw[32:40].hex().upper(),keys_ok=bool(raw[40]),enc_ok=bool(raw[41]),dec_ok=bool(raw[42]),cipher_fixture_ok=bool(raw[43]))
 elif d['scene']==8:
  if len(raw)!=832:raise ValueError('key geometry length')
  d.update(fixture='ACVP-1-1',point=u16(20),component=u16(22),start=u16(24),layer=u16(26),coefficients=[signed(32+2*i) for i in range(8)],layers=[[[signed(64+l*256+i*4),signed(66+l*256+i*4)] for i in range(64)] for l in range(3)])
 elif d['scene']==9:
  if len(raw)!=576:raise ValueError('NTT length')
  d.update(fixture='DEMO-3329-1',inverse=bool(raw[2]),ntt_stage=raw[3],butterfly=u16(20),first=u16(32),second=u16(34),twiddle=u16(36),before=[u16(38),u16(40)],after=[u16(42),u16(44)],coefficients=[u16(64+2*i) for i in range(256)])
 elif 10<=d['scene']<=14:
  if len(raw)!=1088:raise ValueError('renderer length')
  d.update(done=bool(raw[2]),step=u16(20),pending=u16(22),pixels=raw[64:].hex())
 else:raise ValueError('lab scene')
 return d

class Hub(ProtocolHub):
 IDLE=20.;TURN=60.;ONLINE=20.;MAX_WAIT=64;MAX_QUEUE=8
 def __init__(self,args,factory=None,warm_pages=None):
  self.args=args;self.factory=factory or (lambda:Client(args.vendor,args.device,args.output/'transport',args.build))
  self.lock=threading.RLock();self.stop=threading.Event();self.wake=threading.Condition(self.lock)
  self.device=None;self.online=False;self.at=0;self.state=None;self.plane=0;self.session=None;self.gallery_cache={}
  self.cache={};self.latest=None;self.actors={};self.waiters=collections.deque();self.holder=None;self.release_pending=False
  self.queue=collections.deque();self.active=None;self.granted_at=0;self.used_at=0;self.epoch=0;self.kem_epoch=None
  self.warm_pages=GRAPHICS if warm_pages is None else tuple(warm_pages)
  self.metrics=dict(hardware_actions=0,usb_errors=0,usb_retries=0,queue_high=0,grants=0,waits=0,busy=0,denied=0,completed=0,cancelled=0)
  self.stats=None;self.tick_at=0;self.events=collections.deque(maxlen=128);self.event_id=0
  args.output.mkdir(parents=True,exist_ok=True);self.db=sqlite3.connect(args.visits,check_same_thread=False)
  # WAL/NORMAL commits survive relay restarts without serial disk fsync per visit.
  self.db.execute('PRAGMA journal_mode=WAL');self.db.execute('PRAGMA synchronous=NORMAL')
  self.db.executescript('CREATE TABLE IF NOT EXISTS visitors(id TEXT PRIMARY KEY,seen REAL);CREATE TABLE IF NOT EXISTS totals(k TEXT PRIMARY KEY,n INTEGER);INSERT OR IGNORE INTO totals VALUES("visits",0);INSERT OR IGNORE INTO totals VALUES("jobs",0);')
  self.worker=threading.Thread(target=self.run,name='genesis-worker',daemon=True)
 def actor(self,token,visit=False):
  now=time.monotonic()
  with self.lock:
   if token not in self.actors:
    if len(self.actors)>=2048:
     for t,a in list(self.actors.items()):
      if now-a['seen']>self.ONLINE and t!=self.holder and t not in self.waiters:del self.actors[t]
    if len(self.actors)>=2048:raise Error(503,'Visitor capacity reached')
    self.actors[token]=dict(seen=now,persist_at=now,last_seq=0,jobs=collections.OrderedDict())
   a=self.actors[token];a['seen']=now
   if not visit and now-a['persist_at']>=60:
    self.db.execute('UPDATE visitors SET seen=? WHERE id=?',(time.time(),hashlib.sha256(token.encode()).hexdigest()));self.db.commit();a['persist_at']=now
   if visit:
    ident=hashlib.sha256(token.encode()).hexdigest();old=self.db.execute('SELECT seen FROM visitors WHERE id=?',(ident,)).fetchone();wall=time.time()
    if old is None or wall-old[0]>1800:self.db.execute('UPDATE totals SET n=n+1 WHERE k="visits"')
    self.db.execute('INSERT OR REPLACE INTO visitors VALUES(?,?)',(ident,wall));self.db.execute('DELETE FROM visitors WHERE seen<?',(wall-86400*30,));self.db.commit()
   return a
 def grant(self):
  now=time.monotonic()
  if self.active:return
  expired=self.holder and (self.release_pending or now-self.used_at>=self.IDLE or (self.waiters and now-self.granted_at>=self.TURN))
  if expired:
   self.holder=None;self.release_pending=False;self.kem_epoch=None
   while self.queue:
    j=self.queue.popleft();j['status']='cancelled';self.metrics['cancelled']+=1
  while not self.holder and self.waiters:
   t=self.waiters.popleft()
   if t in self.actors and now-self.actors[t]['seen']<=self.ONLINE:
    self.holder=t;self.epoch+=1;self.granted_at=self.used_at=now;self.metrics['grants']+=1
 def control(self,t,op):
  with self.lock:
   self.actor(t);self.grant()
   if op=='take':
    if t!=self.holder and t not in self.waiters:
     if len(self.waiters)>=self.MAX_WAIT:self.metrics['busy']+=1;raise Error(429,'Control queue full; try again')
     self.waiters.append(t);self.metrics['waits']+=1
    self.grant()
   elif op=='release':
    if t==self.holder:self.release_pending=True;self.grant()
    elif t in self.waiters:self.waiters.remove(t)
   else:raise Error(400,'Unknown control action')
   self.wake.notify_all();return self.view_for(t)
 def enqueue(self,t,seq,scene,params,device_session,navigation=False):
  with self.lock:
   a=self.actor(t);self.grant()
   if device_session!=self.session:raise Error(409,'Device session changed; old action rejected')
   if type(seq)!=int or not 1<=seq<=2147483647:raise Error(400,'Invalid sequence')
   if navigation and (type(scene)!=int or scene not in GRAPHICS):raise Error(400,'Only graphics pages draw on navigation; crypto operations require their buttons')
   signature=json.dumps(['view' if navigation else 'action',scene,None if navigation else params],sort_keys=True,separators=(',',':'))
   if seq in a['jobs']:
    j=a['jobs'][seq]
    if j['signature']!=signature:raise Error(409,'Sequence reused with different action')
    return self.receipt(j)
   if seq<=a['last_seq']:raise Error(409,'Expired action sequence; never replayed')
   if t!=self.holder or self.release_pending:self.metrics['denied']+=1;raise Error(403,'Take control before changing the Genesis')
   if not self.online:raise Error(503,'Genesis offline')
   if navigation:
    params=dict(self.cache.get(scene,{}).get('params',starting_params(scene)))
    if scene in (0,4,5):params['step']=0
   self.validate(scene,params)
   # Supersede only waiting page switches, never an accepted calculation.
   if navigation:
    for j in list(self.queue):
     if j['owner']==t and j.get('source')=='navigation':
      self.queue.remove(j);j['status']='cancelled';self.metrics['cancelled']+=1
   if len(self.queue)+(self.active is not None)>=self.MAX_QUEUE:self.metrics['busy']+=1;raise Error(429,'Action queue full; deliberate action not accepted yet')
   j=self.new_job(t,seq,scene,params,'navigation' if navigation else 'button');j['signature']=signature
   self.queue.append(j);a['jobs'][seq]=j;a['last_seq']=seq
   while len(a['jobs'])>128:a['jobs'].popitem(last=False)
   self.metrics['queue_high']=max(self.metrics['queue_high'],len(self.queue)+(self.active is not None));self.used_at=time.monotonic();self.wake.notify_all();return self.receipt(j)
 def new_job(self,owner,seq,scene,params,source):
  self.db.execute('UPDATE totals SET n=n+1 WHERE k="jobs"');number=self.db.execute('SELECT n FROM totals WHERE k="jobs"').fetchone()[0];self.db.commit()
  return dict(job=number,owner=owner,seq=seq,scene=scene,params=params,source=source,status='queued',epoch=self.epoch,queued=time.monotonic())
 def next_job(self):
  # Called only by the USB worker with the scheduler lock held.
  self.grant()
  if self.queue:return self.queue.popleft()
  # A holder may be between crypto stages. Never use the shared ROM scratch
  # for background drawings during their turn, even if its queue is empty.
  if not self.holder:
   for scene in self.warm_pages:
    if scene not in self.cache:return self.new_job(None,None,scene,starting_params(scene),'startup')
 @staticmethod
 def validate(scene,p):
  if type(scene)!=int or scene not in PAGES or not isinstance(p,dict):raise Error(400,'Invalid page')
  if any(type(v)!=int for v in p.values()):raise Error(400,'Integer parameters required')
  spec={0:({'step','plane'},{'step':(-1,1),'plane':(0,1)}),4:({'step','plane'},{'step':(-1,1),'plane':(0,2)}),5:({'step','plane'},{'step':(-1,1),'plane':(0,14)}),2:({'edges'},{'edges':(0,1)}),6:({'mode','shift','size','seed','edges'},{'mode':(0,1),'shift':(-4,4),'size':(6,10),'seed':(0,3),'edges':(0,1)}),7:({'op'},{'op':(0,2)}),8:({'point','layer'},{'point':(0,63),'layer':(0,2)}),9:({'inverse','stage','butterfly'},{'inverse':(0,1),'stage':(0,6),'butterfly':(0,127)})}
  keys,bounds=spec.get(scene,(set(),{}))
  if set(p)!=keys or any(not lo<=p[k]<=hi for k,(lo,hi) in bounds.items()):raise Error(400,'Parameter bounds')
 def receipt(self,j):return {k:j[k] for k in ('job','scene','status','source','error') if k in j}
 def view(self):
  with self.lock:return dict(online=self.online)
 def view_for(self,t):
  with self.lock:
   self.actor(t);self.grant();now=time.monotonic()
   return dict(online=self.online,build=self.args.build,backend='genesis' if self.online else None,device_session=self.session,
    role='controlling' if t==self.holder else 'waiting' if t in self.waiters else 'watching',waiting_position=list(self.waiters).index(t)+1 if t in self.waiters else None,
    idle_seconds=self.IDLE,turn_seconds=self.TURN,queue_limit=self.MAX_WAIT,release_pending=self.release_pending if t==self.holder else False,
    visits=self.db.execute('SELECT n FROM totals WHERE k="visits"').fetchone()[0],online_now=sum(now-a['seen']<=self.ONLINE for a in self.actors.values()),online_window_seconds=self.ONLINE,
    uptime_vb=self.stats['uptime_vb'] if self.online and self.stats else None,hardware_memory=self.stats if self.online else None,
    active=self.receipt(self.active) if self.active else None,latest=self.latest if self.online else None,
    graphics=dict(pages=list(GRAPHICS),ready=[s for s in GRAPHICS if s in self.cache]),
    pages={str(k):v for k,v in self.cache.items()} if self.online else {},metrics=dict(self.metrics),events=list(self.events),event=self.event_id)
 def publish(self,j,data):
  with self.lock:
   self.event_id+=1;r=dict(scene=j['scene'],job=j['job'],source=j.get('source','button'),params=dict(j['params']),device_session=self.session,build=self.args.build,backend='genesis',data=data,confirmed_at=time.time(),event=self.event_id)
   self.cache[j['scene']]=r;self.latest=r;self.events.append(dict(event=self.event_id,job=j['job'],scene=j['scene'],at=r['confirmed_at']));self.at=time.monotonic()
 def read_stats(self):
  raw=self.device.bulk(53,b'');ticks=int.from_bytes(raw[:4],'big')
  if self.stats and ticks<self.stats['uptime_vb'] and self.stats['uptime_vb']-ticks<0xffff0000:raise RuntimeError('Device boot changed')
  self.stats=dict(uptime_vb=ticks,free_heap=int.from_bytes(raw[4:6],'big'),stack_used=int.from_bytes(raw[6:8],'big'),stack_reserved=int.from_bytes(raw[8:10],'big'))
 def perform(self,j):
  scene,p=j['scene'],j['params']
  if scene not in (7,8,9):self.kem_epoch=None
  if scene==7 and p['op']:
   prior=self.cache.get(7,{}).get('data',{})
   if self.kem_epoch!=j['epoch'] or prior.get('stage')!=p['op']:raise Error(409,'Generate first, then Encapsulate, then Decapsulate for your turn')
  self.metrics['hardware_actions']+=1
  if scene==0:return self.acquire_pose(bool(p['step']),p['plane'],p['step']).get('pose')
  if scene in (4,5):
   r=self.acquire_wireframe(dict(scene=scene,operation='load',direction=p['step'],plane=p['plane']))['gallery']
   if 'edges' not in r:r['edges']=self.gallery_cache[(scene,0)]
   return r
  if scene==2:
   self.acquire_gallery(dict(scene=2,operation='load',value=0))
   r=self.acquire_gallery(dict(scene=2,operation='edges',value=p['edges']))['gallery'];r={**self.gallery_cache[(2,0)],**r,'visible':bool(p['edges'])};return r
  if scene==6:return self.acquire_pattern(dict(settings=p))['gallery']
  if scene==7:
   if p['op'] and self.kem_epoch!=j['epoch']:raise Error(409,'Generate a new exchange for your control turn')
   if not p['op']:self.kem_epoch=j['epoch']
   args=[scene,p['op'],0,0,0,0]
  elif scene==8:args=[scene,0,p['point'],p['layer'],0,0]
  elif scene==9:args=[scene,p['inverse'],p['stage'],p['butterfly'],0,0]
  else:args=[scene,0,0,0,0,0]
  if scene!=7:self.kem_epoch=None
  self.device.bulk(50,bytes(args))
  while True:
   header=self.device.bulk(51,b'');length=int.from_bytes(header[4:6],'big');raw=self.device.bulk(52,struct.pack('>H',length));data=lab_result(raw)
   if scene>=10:
    self.publish(j,data)
    if not data['done'] or data['pending']:continue
   return data
 def disconnect(self):
  with self.lock:
   self.online=False;self.cache.clear();self.latest=None;self.gallery_cache.clear();self.state=None;self.session=None;self.stats=None;self.kem_epoch=None
  if self.device:self.device.close();self.device=None
 def run(self):
  heartbeat=0
  while not self.stop.is_set():
   j=None
   try:
    if self.device is None:
     self.device=self.factory();self.device.hello()
     with self.lock:self.session=uuid.uuid4().hex;self.stats=None
     self.read_stats()
     with self.lock:self.online=True;self.at=time.monotonic()
    with self.lock:
     j=self.next_job()
     if j:self.active=j;j['status']='running'
    if j:
     data=self.perform(j);self.publish(j,data);self.read_stats()
     with self.lock:j['status']='complete';self.metrics['completed']+=1
    elif time.monotonic()-heartbeat>2:
     self.device.heartbeat();self.read_stats();heartbeat=time.monotonic()
    else:self.stop.wait(.025)
   except Error as e:
    if j:j['status']='failed';j['error']=e.message
   except Exception as e:
    with self.lock:
     if j:j['status']='failed';j['error']='Hardware communication failed; action not retried'
     self.metrics['usb_errors']+=1
     while self.queue:
      q=self.queue.popleft();q['status']='cancelled';self.metrics['cancelled']+=1
    self.disconnect();self.stop.wait(1)
   finally:
    if j:
     with self.lock:
      self.active=None;self.used_at=time.monotonic();self.grant()
  self.disconnect()

class Server(ThreadingHTTPServer):
 daemon_threads=True;request_queue_size=1024
 def __init__(self,address,hub):self.hub=hub;self.connections=threading.BoundedSemaphore(1024);super().__init__(address,Handler)
 def process_request(self,request,address):
  if not self.connections.acquire(blocking=False):request.close();return
  try:super().process_request(request,address)
  except BaseException:self.connections.release();raise
 def process_request_thread(self,request,address):
  try:super().process_request_thread(request,address)
  finally:self.connections.release()
class Handler(BaseHTTPRequestHandler):
 protocol_version='HTTP/1.1'
 def log_message(self,*args):pass
 def setup(self):super().setup();self.connection.settimeout(5)
 def send(self,code,data,mime='application/json',cookie=None):
  body=data if isinstance(data,bytes) else json.dumps(data,separators=(',',':')).encode()
  self.send_response(code);self.send_header('Content-Type',mime);self.send_header('Content-Length',str(len(body)));self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff');self.send_header('Connection','close')
  if cookie:self.send_header('Set-Cookie',f'cgvisitor={cookie}; Path=/; HttpOnly; SameSite=Strict; Max-Age=43200'+('' if self.server.hub.args.test else '; Secure'))
  self.end_headers()
  try:self.wfile.write(body)
  except (BrokenPipeError,ConnectionResetError):pass
 def token(self):
  try:t=SimpleCookie(self.headers.get('Cookie','')).get('cgvisitor');t=t.value if t else None
  except Exception:t=None
  return t if t and re.fullmatch('[a-f0-9]{32}',t) else None
 def allowed(self,post=False):
  host=self.headers.get('Host','');local=(f'127.0.0.1:{self.server.server_port}',f'localhost:{self.server.server_port}')
  public='www.postquantumcryptogenesis.com'
  if host not in (*local,public):raise Error(400,'Host')
  if post and self.headers.get('Origin') not in (('http://'+host,None) if host in local else ('https://'+public,)):raise Error(403,'Origin')
 def do_GET(self):
  try:
   self.allowed();path=urlsplit(self.path).path;h=self.server.hub
   if path=='/api/state':
    t=self.token()
    if not t:raise Error(401,'Register browsing session')
    return self.send(200,h.view_for(t))
   if path in ('/','/tesseract','/tesseract/','/key-exchange','/key-geometry','/ntt'):return self.send(200,(h.args.web/'index.html').read_bytes(),'text/html; charset=utf-8')
   assets={'/geometry.js':('geometry.js','text/javascript'),'/geometry.css':('geometry.css','text/css'),'/code.json':('code.json','application/json')}
   if path in assets:
    f,m=assets[path];return self.send(200,(h.args.web/f).read_bytes(),m)
   raise Error(404,'Not found')
  except Error as e:self.send(e.status,dict(error=e.message))
 def do_POST(self):
  try:
   self.allowed(True);h=self.server.hub;n=int(self.headers.get('Content-Length','0'))
   if not 0<n<=512 or self.headers.get('Transfer-Encoding'):raise Error(400,'Body bound')
   d=json.loads(self.rfile.read(n));t=self.token()
   if self.path=='/api/visit':
    t=t or uuid.uuid4().hex;h.actor(t,True);return self.send(200,dict(registered=True),cookie=t)
   if not t:raise Error(401,'Register browsing session')
   if self.path=='/api/control' and set(d)=={'action'}:return self.send(200,h.control(t,d['action']))
   if self.path=='/api/action' and set(d)=={'seq','scene','params','device_session'}:return self.send(202,h.enqueue(t,d['seq'],d['scene'],d['params'],d['device_session']))
   if self.path=='/api/navigate' and set(d)=={'seq','scene','device_session'}:return self.send(202,h.enqueue(t,d['seq'],d['scene'],None,d['device_session'],navigation=True))
   if self.path=='/api/job' and set(d)=={'seq'}:
    with h.lock:
     j=h.actor(t)['jobs'].get(d['seq'])
     if j:return self.send(200,h.receipt(j))
    raise Error(404,'Job expired')
   raise Error(404,'Not found')
  except Error as e:self.send(e.status,dict(error=e.message))
  except (ValueError,TypeError,KeyError):self.send(400,dict(error='Invalid request'))

def main():
 p=argparse.ArgumentParser();p.add_argument('--vendor',type=Path,required=True);p.add_argument('--device',default='/dev/ttyACM0');p.add_argument('--build',required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--web',type=Path,required=True);p.add_argument('--visits',type=Path,required=True);p.add_argument('--port',type=int,default=8090);p.add_argument('--test',action='store_true');a=p.parse_args()
 h=Hub(a);s=Server(('127.0.0.1',a.port),h);h.worker.start()
 signal.signal(signal.SIGTERM,lambda *_:threading.Thread(target=s.shutdown).start());signal.signal(signal.SIGINT,lambda *_:threading.Thread(target=s.shutdown).start())
 print(json.dumps(dict(role='physical-lab',build=a.build,port=a.port)),flush=True)
 try:s.serve_forever(.1)
 finally:s.server_close();h.stop.set();h.worker.join(85);h.db.close();print('LAB_STOPPED_USB_RELEASED',flush=True)
if __name__=='__main__':main()

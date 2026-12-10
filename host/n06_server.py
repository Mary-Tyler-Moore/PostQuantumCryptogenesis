#!/usr/bin/env python3
"""Physical Genesis page; loopback by default, explicit LAN IPv4 opt-in."""
import argparse,copy,ipaddress,json,os,queue,re,signal,threading,time,uuid
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from n06_device import Client

class Busy(Exception):pass
class Unavailable(Exception):pass

class Operations:
    def __init__(self,device_factory,port,log,ttl=300,maximum=64,poll=2):
        self.factory=device_factory;self.port=port;self.log_path=Path(log);self.log_path.parent.mkdir(parents=True,exist_ok=True)
        self.ttl=ttl;self.maximum=maximum;self.poll=poll;self.lock=threading.RLock();self.jobs={};self.active=None
        self.connected=False;self.epoch=0;self.identity=None;self.actual_build=None;self.telemetry={};self.sampled=None;self.reason='hardware unavailable'
        self.tasks=queue.Queue(maxsize=1);self.stopping=threading.Event();self.thread=threading.Thread(target=self.work,name='genesis-owner',daemon=True)
    def log(self,row):
        with self.log_path.open('a') as f:f.write(json.dumps(row)+'\n')
    def presence(self):
        try:
            s=os.stat(self.port);return (s.st_ino,s.st_rdev)
        except OSError:return None
    def expire(self):
        now=time.monotonic()
        for key in list(self.jobs):
            job=self.jobs[key]
            if key!=self.active and now-job['_updated']>=self.ttl:del self.jobs[key]
    def unavailable(self,reason='hardware unavailable'):
        with self.lock:
            if self.connected:self.epoch+=1;self.log({'event':'DISCONNECTED','epoch':self.epoch})
            self.connected=False;self.identity=None;self.telemetry={};self.sampled=None;self.reason=reason
    def snapshot(self):
        with self.lock:
            self.expire()
            if not self.presence():self.unavailable()
            return {'connection':'connected' if self.connected else 'unavailable','backend':'genesis','rom_build':self.actual_build if self.connected else None,'capabilities':{'multiply':True,'keygen_fixtures':['ACVP-1-1'],'chunk_bytes':16,'frame_bytes':40},'uptime_vblanks':self.telemetry.get('uptime_vb'),'completed_device_requests':self.telemetry.get('completed'),'sample_age_seconds':None if self.sampled is None else round(time.monotonic()-self.sampled,3),'active_job':self.active,'epoch':self.epoch,'message':None if self.connected else self.reason}
    def public_job(self,job):
        result={k:copy.deepcopy(v) for k,v in job.items() if not k.startswith('_')}
        if job['_epoch']!=self.epoch or not self.connected:
            result.update(state='unavailable',result=None,error='hardware unavailable; prior result invalidated',stale=True)
        return result
    def get_job(self,job_id):
        with self.lock:
            self.snapshot();job=self.jobs.get(job_id)
            return self.public_job(job) if job else None
    def submit(self,operation,args):
        with self.lock:
            self.snapshot()
            if not self.connected or self.presence()!=self.identity:raise Unavailable()
            if self.active:raise Busy()
            if len(self.jobs)>=self.maximum:
                # Bound memory even with many completed jobs in the TTL window.
                oldest=min(self.jobs,key=lambda k:self.jobs[k]['_updated']);del self.jobs[oldest]
            job_id=uuid.uuid4().hex
            job={'request_id':job_id,'backend':'genesis','operation':operation,'state':'queued','result':None,'error':None,'_epoch':self.epoch,'_updated':time.monotonic()}
            self.jobs[job_id]=job;self.active=job_id;self.tasks.put_nowait((job_id,args));self.log({'event':'JOB_ACCEPTED','request_id':job_id,'operation':operation,'backend':'genesis','epoch':self.epoch})
            return self.public_job(job)
    def start(self):self.thread.start()
    def stop(self):
        self.stopping.set();self.thread.join(timeout=90)
        if self.thread.is_alive():raise RuntimeError('USB owner did not stop within bound')
    def work(self):
        device=None;next_poll=0
        try:
            device=self.factory() # exactly one lifetime owner / shared vendor lock
            while not self.stopping.is_set():
                identity=self.presence()
                if identity is None:self.unavailable()
                elif not self.connected or identity!=self.identity:
                    if time.monotonic()>=next_poll:
                        try:
                            if self.connected:self.unavailable('USB identity changed')
                            device.hello();telemetry=device.status()
                            with self.lock:
                                self.connected=True;self.identity=identity;self.actual_build=device.actual_build;self.telemetry=telemetry;self.sampled=time.monotonic();self.reason=None
                                self.log({'event':'CONNECTED','epoch':self.epoch,'rom_build':self.actual_build,'uptime_vblanks':telemetry['uptime_vb'],'completed_device_requests':telemetry['completed']})
                        except Exception:
                            self.actual_build=getattr(device,'actual_build',None);self.unavailable('device unavailable or ROM identity mismatch')
                        next_poll=time.monotonic()+self.poll
                try:job_id,args=self.tasks.get(timeout=0.1)
                except queue.Empty:
                    if self.connected and time.monotonic()>=next_poll:
                        try:
                            telemetry=device.status()
                            with self.lock:self.telemetry=telemetry;self.sampled=time.monotonic()
                        except Exception:self.unavailable()
                        next_poll=time.monotonic()+self.poll
                    continue
                start=time.monotonic()
                with self.lock:
                    job=self.jobs[job_id];job['state']='running'
                try:
                    if not self.connected or self.presence()!=self.identity:raise Unavailable()
                    result=device.multiply(**args) if job['operation']=='multiply' else device.verified_keygen()
                    telemetry=device.status()
                    with self.lock:
                        if not self.connected or self.presence()!=self.identity or job['_epoch']!=self.epoch:raise Unavailable()
                        self.telemetry=telemetry;self.sampled=time.monotonic();job.update(state='succeeded' if result.get('verified',True) else 'failed',result=result,elapsed_seconds=time.monotonic()-start)
                except Exception:
                    self.unavailable()
                    with self.lock:job.update(state='unavailable',result=None,error='hardware unavailable; operation was not retried',elapsed_seconds=time.monotonic()-start)
                finally:
                    with self.lock:
                        job['_updated']=time.monotonic();self.active=None
                        self.log({'event':'JOB_FINISHED',**self.public_job(job)})
                    next_poll=time.monotonic()+self.poll
        except Exception:
            self.unavailable('USB owner unavailable');self.log({'event':'OWNER_UNAVAILABLE'})
        finally:
            if device is not None:
                cleared=False
                try:
                    if self.connected and self.presence()==self.identity:device.clear();cleared=True
                except Exception:pass
                finally:device.close()
                self.log({'event':'OWNER_RELEASED','retained_state_cleared':cleared})
            self.unavailable('server stopped')

PAGE=Path(__file__).with_name('n06_page.html')
def bind_address(value):
    """Require one literal unicast IPv4 address; never a wildcard or DNS name."""
    try:address=ipaddress.IPv4Address(value)
    except ipaddress.AddressValueError:raise ValueError('bind must be a literal unicast IPv4 address') from None
    if address.is_unspecified or address.is_multicast or int(address)==0xffffffff:
        raise ValueError('bind must select one unicast address, not a wildcard or broadcast')
    return str(address)

class Server(ThreadingHTTPServer):
    daemon_threads=True
    def __init__(self,port,operations,bind='127.0.0.1'):
        super().__init__((bind_address(bind),port),Handler);self.operations=operations
        self.authority=f'{self.server_address[0]}:{self.server_port}';self.origin='http://'+self.authority

class Handler(BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def setup(self):
        super().setup();self.connection.settimeout(3)
    def log_message(self,*args):pass # never log bodies/headers, including rejected inputs
    def send(self,status,data,html=False):
        self.close_connection=True
        raw=data if html else json.dumps(data).encode()
        self.send_response(status);self.send_header('Content-Type','text/html; charset=utf-8' if html else 'application/json');self.send_header('Content-Length',str(len(raw)));self.send_header('Connection','close');self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff');self.send_header('Referrer-Policy','no-referrer');self.send_header('Content-Security-Policy',"default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'");self.end_headers();self.wfile.write(raw)
    def fail(self,status,error):self.close_connection=True;self.send(status,{'error':error,'result':None})
    def host_ok(self):return self.headers.get_all('Host',[])==[self.server.authority]
    def do_GET(self):
        if not self.host_ok():return self.fail(403,'Host not allowed')
        if self.path=='/':return self.send(200,PAGE.read_bytes(),True)
        if self.path=='/api/status':return self.send(200,self.server.operations.snapshot())
        if re.fullmatch(r'/api/jobs/[0-9a-f]{32}',self.path):
            job=self.server.operations.get_job(self.path.rsplit('/',1)[1])
            return self.send(200,job) if job else self.fail(404,'job not found or expired')
        return self.fail(405 if self.path in ('/api/multiply','/api/keygen') else 404,'method not allowed' if self.path in ('/api/multiply','/api/keygen') else 'not found')
    def do_POST(self):
        if not self.host_ok() or self.headers.get_all('Origin',[])!=[self.server.origin]:return self.fail(403,'Host or Origin not allowed')
        if self.path not in ('/api/multiply','/api/keygen'):return self.fail(405,'method not allowed')
        if self.headers.get('Transfer-Encoding') or len(self.headers.get_all('Content-Length',[]))!=1:return self.fail(400,'explicit body length required')
        try:size=int(self.headers['Content-Length'])
        except ValueError:return self.fail(400,'invalid body length')
        if size<1 or size>1024:return self.fail(413,'body size limit')
        if self.headers.get('Content-Type','').lower()!='application/json':return self.fail(415,'application/json required')
        self.connection.settimeout(3)
        def object_pairs(pairs):
            out={}
            for k,v in pairs:
                if k in out:raise ValueError('duplicate key')
                out[k]=v
            return out
        try:
            body=self.rfile.read(size)
            if len(body)!=size:raise ValueError('incomplete')
            data=json.loads(body,object_pairs_hook=object_pairs,parse_constant=lambda v:(_ for _ in ()).throw(ValueError('constant')))
        except Exception:return self.fail(400,'invalid JSON body')
        operation=self.path.rsplit('/',1)[1]
        if not isinstance(data,dict):return self.fail(400,'JSON object required')
        if operation=='multiply':
            if set(data)!={'a','b'} or any(type(data[k]) is not int or not -32768<=data[k]<=32767 for k in ('a','b')):return self.fail(400,'a and b must be signed16 integers')
        elif data!={'fixture':'ACVP-1-1'}:return self.fail(400,'only fixture ACVP-1-1 is allowed')
        try:job=self.server.operations.submit(operation,data)
        except Busy:return self.fail(409,'device busy')
        except Unavailable:return self.fail(503,'hardware unavailable')
        self.send(202,job)
    def do_PUT(self):self.fail(405,'method not allowed')
    do_DELETE=do_PATCH=do_OPTIONS=do_HEAD=do_TRACE=do_PUT


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--bind',default='127.0.0.1',help='one local IPv4 address; default127.0.0.1');p.add_argument('--port',type=int,default=8080);p.add_argument('--device',default='/dev/ttyACM0');p.add_argument('--vendor',type=Path,required=True);p.add_argument('--build',required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
    try:a.bind=bind_address(a.bind)
    except ValueError as error:p.error(str(error))
    if not 1<=a.port<=65535:p.error('port must be1..65535')
    if not re.fullmatch('[0-9a-f]{12}',a.build):p.error('exact12-digit ROM build required')
    operations=Operations(lambda:Client(a.vendor,a.device,a.output/'transport',a.build),a.device,a.output/'server.jsonl')
    server=Server(a.port,operations,bind=a.bind);operations.start();stop=threading.Event()
    def end(*_):
        if not stop.is_set():stop.set();threading.Thread(target=server.shutdown,daemon=True).start()
    signal.signal(signal.SIGINT,end);signal.signal(signal.SIGTERM,end)
    print(json.dumps({'url':server.origin+'/','backend':'genesis','expected_rom_build':a.build,'pid':os.getpid()}),flush=True)
    try:server.serve_forever(poll_interval=0.2)
    finally:server.server_close();operations.stop();print('USB_OWNER_RELEASED',flush=True)
if __name__=='__main__':main()

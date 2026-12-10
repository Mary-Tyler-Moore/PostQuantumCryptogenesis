#!/usr/bin/env python3
"""Loopback geometry relay. One USB owner; coordinates come only from the ROM."""
import argparse
import json
import os
from pathlib import Path
import queue
import signal
import struct
import threading
import time
import uuid
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from urllib.parse import urlsplit
from n10_transport import Client

WEB=Path(__file__).with_name('geometry-web')
ASSETS={'/geometry.js':('geometry.js','text/javascript; charset=utf-8'),
        '/geometry.css':('geometry.css','text/css; charset=utf-8')}
class Unavailable(Exception):pass
class Busy(Exception):pass

def pose(raw):
    if len(raw)!=80 or any(raw[76:]):raise ValueError('geometry length/reserved')
    xy=struct.unpack('>32h',raw[:64])
    angle,plane,vblank,generation=struct.unpack('>HHII',raw[64:76])
    if angle>255 or plane>1:raise ValueError('geometry metadata')
    return dict(vertices=[list(xy[i:i+2]) for i in range(0,32,2)],
                angle=angle,plane=plane,vblank=vblank,generation=generation)

def gallery_pose(raw,scene,full):
    if len(raw)<16:raise ValueError('gallery header')
    version,kind,step,selected,n,e,vblank,generation=struct.unpack('>4BHHII',raw[:16])
    if version!=1 or kind!=scene or scene not in (1,2,3):raise ValueError('gallery version/scene')
    if scene==1 and (n,e)!=(64,192) or scene==2 and (n,e)!=(61,108) or scene==3 and (not 3<=step<=16 or (n,e)!=(step,step)):raise ValueError('gallery counts')
    if scene==1 and (step>=12 or selected>=64) or scene!=1 and selected!=255:raise ValueError('gallery selection')
    result=dict(scene=scene,step=step,selected=selected,point_count=n,edge_count=e,vblank=vblank,generation=generation)
    if full:
        length={1:656,2:480,3:112}[scene];end=16+4*n+2*e
        if len(raw)!=length or end>length or any(raw[end:]):raise ValueError('gallery length/padding')
        points=struct.unpack('>'+str(2*n)+'h',raw[16:16+4*n])
        result['vertices']=[list(points[i:i+2]) for i in range(0,2*n,2)]
        edges=[list(raw[i:i+2]) for i in range(16+4*n,end,2)]
        if any(a>=n or b>=n or a==b for a,b in edges):raise ValueError('gallery edge index')
        result['edges']=edges
    elif len(raw)!=16:raise ValueError('orbit length')
    return result

def wireframe_pose(raw,scene,full):
    if scene not in (4,5):raise ValueError('wireframe scene')
    n,e=(27,54) if scene==4 else (64,192)
    length=({4:240,5:656} if full else {4:128,5:272})[scene]
    if len(raw)!=length:raise ValueError('wireframe length')
    version,kind,angle,plane,points,edges,vblank,generation=struct.unpack('>4BHHII',raw[:16])
    if (version,kind,points,edges)!=(2,scene,n,e) or plane>=(3 if scene==4 else 15):raise ValueError('wireframe metadata')
    end=16+4*n+(2*e if full else 0)
    if any(raw[end:]):raise ValueError('wireframe padding')
    xy=struct.unpack('>'+str(2*n)+'h',raw[16:16+4*n])
    result=dict(scene=scene,angle=angle,plane=plane,point_count=n,edge_count=e,vblank=vblank,generation=generation,vertices=[list(xy[i:i+2]) for i in range(0,2*n,2)])
    if full:
        result['edges']=[list(raw[i:i+2]) for i in range(16+4*n,end,2)]
        if any(a>=n or b>=n or a==b for a,b in result['edges']):raise ValueError('wireframe edge index')
    return result

def pattern_pose(raw):
    if len(raw)<32 or len(raw)>5120 or len(raw)%16:raise ValueError('pattern length')
    version,scene,mode,seed,shift,size,visible,reserved=raw[:8]
    n,e,dep,length,generation,vblank,source=struct.unpack('>4HIIH',raw[8:26])
    end=32+n*8+e*2+dep*6
    if (version,scene,reserved)!=(1,6,0) or mode>1 or seed>3 or shift>8 or not 6<=size<=10 or visible>1 or n>160 or dep>160 or e>1536 or source>1536 or length!=len(raw) or end>length or any(raw[26:32]) or any(raw[end:]):raise ValueError('pattern bounds')
    ids=[];vertices=[];colors=[]
    for i in range(n):
        identity,x,y,color,padding=struct.unpack_from('>HhhBB',raw,32+i*8)
        if identity>=729 or color not in (1,3) or padding:raise ValueError('point record')
        ids.append(identity);vertices.append([x,y]);colors.append(color)
    if len(set(ids))!=n:raise ValueError('duplicate lattice ID')
    at=32+n*8;edges=[list(raw[i:i+2]) for i in range(at,at+2*e,2)]
    if any(a>=n or b>=n or a>=b for a,b in edges) or (visible and e!=source) or (not visible and e):raise ValueError('edges')
    departures=[]
    for i in range(dep):
        identity,x,y=struct.unpack_from('>Hhh',raw,at+2*e+i*6)
        if identity>=729 or identity in ids:raise ValueError('departure ID')
        departures.append(dict(id=identity,xy=[x,y]))
    if len({p['id'] for p in departures})!=dep:raise ValueError('duplicate departure')
    return dict(scene=6,mode=mode,seed=seed,shift=shift-4,size=size,edges_visible=bool(visible),point_count=n,edge_count=e,source_edge_count=source,vertices=vertices,ids=ids,colors=colors,edges=edges,departures=departures,generation=generation,vblank=vblank)

class Hub:
    def __init__(self,args,factory=None):
        self.args=args;self.factory=factory or (lambda:Client(args.vendor,args.device,args.output/'transport',args.build))
        self.lock=threading.Lock();self.jobs=queue.Queue(maxsize=1);self.control_lock=threading.Lock()
        self.stop=threading.Event();self.online=False;self.at=0;self.state=None
        self.device=None;self.plane=0;self.session=None;self.gallery_cache={};self.worker=threading.Thread(target=self.run)
    def view(self):
        with self.lock:
            age=time.monotonic()-self.at if self.at else None
            online=self.online and age is not None and age<(30 if self.control_lock.locked() else 3)
            return dict(online=online,error=None if online else 'Genesis disconnected',
                        build=self.args.build,backend='genesis' if online else None,
                        pose=self.state if online else None,device_session=self.session if online else None)
    def rotate(self,advance,plane,direction=None):
        if type(advance)!=bool or type(plane)!=int or plane not in (0,1):raise ValueError('rotation bounds')
        if direction is not None and (type(direction)!=int or direction not in (-1,1)):raise ValueError('direction')
        return self.submit(dict(advance=advance,plane=plane,direction=direction))
    def gallery(self,scene,operation,value):
        if type(scene)!=int or scene not in (1,2,3) or operation not in ('load','step','edges'):raise ValueError('scene operation')
        if operation=='edges' and (scene!=2 or type(value)!=int or value not in (0,1)):raise ValueError('edges')
        if type(value)!=int or operation=='step' and (scene!=1 or value not in (-1,0,1)) or operation=='load' and ((scene==3 and not 3<=value<=16) or (scene!=3 and value!=0)):raise ValueError('gallery value')
        return self.submit(dict(scene=scene,operation=operation,value=value,advance=False))
    def wireframe(self,scene,operation,direction,plane):
        if type(scene)!=int or scene not in (4,5) or operation not in ('load','pose'):raise ValueError('wireframe operation')
        if type(direction)!=int or direction not in (-1,0,1) or operation=='load' and direction!=0:raise ValueError('direction')
        if type(plane)!=int or not 0<=plane<(3 if scene==4 else 15):raise ValueError('plane')
        return self.submit(dict(wireframe=True,scene=scene,operation=operation,direction=direction,plane=plane,advance=direction!=0))
    def pattern(self,data):
        if set(data)!={'mode','shift','size','seed','edges'} or any(type(v)!=int for v in data.values()):raise ValueError('pattern fields')
        if data['mode'] not in (0,1) or not -4<=data['shift']<=4 or not 6<=data['size']<=10 or not 0<=data['seed']<=3 or data['edges'] not in (0,1):raise ValueError('pattern bounds')
        return self.submit(dict(pattern=True,settings=data,advance=False))
    def submit(self,parameters):
        if not self.view()['online']:raise Unavailable()
        if not self.control_lock.acquire(blocking=False):raise Busy()
        try:
            job={**parameters,'done':threading.Event(),'cancel':False,'queued_at':time.monotonic()}
            try:self.jobs.put_nowait(job)
            except queue.Full:raise Busy() from None
            if not job['done'].wait(30 if parameters.get('pattern') else 16):
                job['cancel']=True
                raise Unavailable()
            if job.get('error'):raise Unavailable()
            return job['result']
        finally:self.control_lock.release()
    def acquire_pose(self,advance,plane,direction=None):
        state=pose(self.device.bulk(34,bytes([plane])) if direction==-1 else self.device.bulk(31,bytes([int(advance),plane])))
        with self.lock:
            self.state=state;self.plane=state['plane'];self.at=time.monotonic();self.online=True
        return dict(online=True,error=None,build=self.args.build,backend='genesis',pose=state,device_session=self.session)
    def acquire_gallery(self,job):
        if not getattr(self.device,'gallery_supported',False):raise ValueError('gallery ROM required')
        scene=job['scene'];key=(scene,job['value'] if scene==3 else 0)
        if job['operation']=='load':
            fresh=key not in self.gallery_cache
            if fresh:
                self.gallery_cache[key]=gallery_pose(self.device.bulk(32,bytes(key)),scene,True)
            data=dict(self.gallery_cache[key])
            if scene==1:data.update(gallery_pose(self.device.bulk(33,b'\0'),1,False))
            elif not fresh:data.update(gallery_pose(self.device.bulk(37,bytes([scene,0 if scene==2 else 1,job['value'] if scene==3 else 0])),scene,False))
        elif job['operation']=='edges':
            data=gallery_pose(self.device.bulk(37,bytes([2,job['value'],0])),2,False)
        else:
            value={-1:2,0:0,1:1}[job['value']]
            data=gallery_pose(self.device.bulk(33,bytes([value])),1,False)
        with self.lock:self.at=time.monotonic();self.online=True
        return dict(online=True,build=self.args.build,device_session=self.session,gallery=data)
    def acquire_wireframe(self,job):
        if not getattr(self.device,'wireframe_supported',False):raise ValueError('wireframe ROM required')
        scene=job['scene'];key=(scene,0);loading=job['operation']=='load'
        if loading and key not in self.gallery_cache:
            data=wireframe_pose(self.device.bulk(35,bytes([scene,job['plane']])),scene,True)
            self.gallery_cache[key]=data['edges']
        else:
            data=wireframe_pose(self.device.bulk(36,bytes([scene,{-1:2,0:0,1:1}[job['direction']],job['plane']])),scene,False)
            if loading:data['edges']=self.gallery_cache[key]
        with self.lock:self.at=time.monotonic();self.online=True
        return dict(online=True,build=self.args.build,device_session=self.session,gallery=data)
    def acquire_pattern(self,job):
        if not getattr(self.device,'pattern_supported',False):raise ValueError('pattern ROM required')
        d=job['settings'];header=self.device.bulk(40,bytes([d['mode'],d['shift']+4,d['size'],d['seed'],d['edges']]))
        if len(header)!=16:raise ValueError('pattern metadata')
        length=struct.unpack_from('>H',header,14)[0]
        raw=self.device.bulk(41,struct.pack('>H',length))
        if raw[:16]!=header:raise ValueError('pattern snapshot changed')
        data=pattern_pose(raw)
        with self.lock:self.at=time.monotonic();self.online=True
        return dict(online=True,build=self.args.build,device_session=self.session,gallery=data)
    def disconnect(self):
        with self.lock:self.online=False;self.state=None;self.session=None;self.gallery_cache.clear()
        if self.device:
            self.device.close();self.device=None
    def run(self):
        while not self.stop.is_set():
            job=None
            try:
                if not self.args.armed:raise Unavailable()
                if self.device is None:
                    self.device=self.factory();self.device.hello();self.session=uuid.uuid4().hex;self.gallery_cache.clear()
                    self.acquire_pose(False,self.plane)
                try:job=self.jobs.get(timeout=1)
                except queue.Empty:pass
                if self.stop.is_set():break
                if job is None and hasattr(self.device,'heartbeat'):
                    self.device.heartbeat()
                    with self.lock:self.at=time.monotonic();self.online=True
                    continue
                if job and job['cancel']:continue
                # Heartbeats read the current pose without advancing the angle.
                started=time.monotonic()
                result=self.acquire_pattern(job) if job and job.get('pattern') else self.acquire_wireframe(job) if job and job.get('wireframe') else self.acquire_gallery(job) if job and 'scene' in job else self.acquire_pose(job['advance'] if job else False,job['plane'] if job else self.plane,job.get('direction') if job else None)
                elapsed=time.monotonic()-started
                with (self.args.output/'relay-timing.jsonl').open('a') as log:
                    log.write(json.dumps({'generation':result.get('pose',result.get('gallery'))['generation'],'advance':job['advance'] if job else False,'queue_seconds':started-job['queued_at'] if job else 0,'processing_seconds':elapsed})+'\n')
                if job:job['result']=result
            except Exception:
                self.disconnect()
                if job:job['error']=True
                self.stop.wait(1)
            finally:
                if job:job['done'].set()
        self.disconnect()
        while not self.jobs.empty():
            job=self.jobs.get_nowait();job['error']=True;job['done'].set()
        print('GEOMETRY_STOPPED_USB_RELEASED',flush=True)

class Server(ThreadingHTTPServer):
    daemon_threads=True
    request_queue_size=8
    def __init__(self,address,hub):
        self.hub=hub;self.connections=threading.BoundedSemaphore(8)
        super().__init__(address,Handler)
    def process_request(self,request,address):
        if not self.connections.acquire(blocking=False):request.close();return
        try:super().process_request(request,address)
        except BaseException:self.connections.release();raise
    def process_request_thread(self,request,address):
        try:super().process_request_thread(request,address)
        finally:self.connections.release()
class Handler(BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def setup(self):self.request.settimeout(5);super().setup()
    def log_message(self,*args):pass
    def send(self,code,body,mime='application/json'):
        if not isinstance(body,bytes):body=json.dumps(body).encode()
        self.send_response(code);self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(body)));self.send_header('Cache-Control','no-store')
        self.send_header('X-Content-Type-Options','nosniff');self.send_header('Connection','close')
        self.end_headers()
        try:self.wfile.write(body)
        except (BrokenPipeError,ConnectionResetError):pass
    def request_allowed(self,control=False):
        host=self.headers.get('Host','');origin=self.headers.get('Origin')
        local=(f'127.0.0.1:{self.server.server_port}',f'localhost:{self.server.server_port}')
        public=getattr(self.server.hub.args,'public_origin',None)
        if host in local:return not control or origin is None or origin=='http://'+host
        if public and host==urlsplit(public).netloc:return not control or origin==public
        return False
    def do_GET(self):
        if not self.request_allowed():return self.send(400,{'error':'Invalid host'})
        path=urlsplit(self.path).path
        if path=='/api/state':return self.send(200,self.server.hub.view())
        if path in ('/','/tesseract','/tesseract/'):
            return self.send(200,(WEB/'index.html').read_bytes(),'text/html; charset=utf-8')
        if path in ASSETS:
            name,mime=ASSETS[path];return self.send(200,(WEB/name).read_bytes(),mime)
        self.send(404,{'error':'Not found'})
    def do_POST(self):
        try:
            if not self.request_allowed(control=True):raise ValueError('origin')
            n=int(self.headers.get('Content-Length','0'))
            if not 0<n<=128 or self.headers.get('Transfer-Encoding'):raise ValueError('body bound')
            data=json.loads(self.rfile.read(n))
            if not isinstance(data,dict):raise ValueError('object required')
            if self.path=='/api/pattern':return self.send(200,self.server.hub.pattern(data))
            if self.path=='/api/wireframe':
                if set(data)!={'scene','operation','direction','plane'}:raise ValueError('fields')
                return self.send(200,self.server.hub.wireframe(data['scene'],data['operation'],data['direction'],data['plane']))
            if self.path=='/api/gallery':
                if set(data)!={'scene','operation','value'}:raise ValueError('fields')
                return self.send(200,self.server.hub.gallery(data['scene'],data['operation'],data['value']))
            if self.path!='/api/rotate':return self.send(404,{'error':'Not found'})
            if set(data) not in ({'advance','plane'},{'advance','plane','direction'}):raise ValueError('fields')
            self.send(200,self.server.hub.rotate(data['advance'],data['plane'],data.get('direction')))
        except Busy:self.send(409,{'error':'Genesis busy'})
        except Unavailable:self.send(503,{'error':'Genesis disconnected'})
        except (ValueError,KeyError,TypeError):self.send(400,{'error':'Invalid request'})

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port',type=int,default=8090);p.add_argument('--vendor',type=Path,required=True)
    p.add_argument('--device',default='/dev/ttyACM0');p.add_argument('--build',required=True)
    p.add_argument('--output',type=Path,required=True);p.add_argument('--armed',action='store_true')
    p.add_argument('--public-origin',choices=['https://www.postquantumcryptogenesis.com'],help='Exact HTTPS origin permitted for public controls')
    a=p.parse_args()
    if not 1024<=a.port<=65535 or len(a.build)!=12 or any(c not in '0123456789abcdef' for c in a.build):p.error('port/build')
    a.output.mkdir(parents=True,exist_ok=True)
    hub=Hub(a);server=Server(('127.0.0.1',a.port),hub);hub.worker.start()
    def stop(*_):threading.Thread(target=server.shutdown,daemon=True).start()
    signal.signal(signal.SIGINT,stop);signal.signal(signal.SIGTERM,stop)
    print(json.dumps({'role':'geometry','build':a.build,'pid':os.getpid(),'bind':server.server_address,'armed':a.armed}),flush=True)
    try:server.serve_forever(.2)
    finally:server.server_close();hub.stop.set();hub.worker.join(20)
if __name__=='__main__':main()

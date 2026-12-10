#!/usr/bin/env python3
"""Loopback-only read-only Genesis HTTP byte relay. Offline until --armed.

No page/template rendering, crypto routes, credentials, deployment or reset.
The ROM generates every successful HTTP status line, header and body byte.
Host-generated503/400/405/431 responses describe unavailable/rejected traffic.
"""
import argparse,hashlib,json,os,signal,socket,socketserver,threading,time,uuid
from pathlib import Path
from n09_http import Client,MAX_REQUEST,MAX_RESPONSE

def response_parts(raw):
 if len(raw)>MAX_RESPONSE:raise ValueError('response bound')
 head,sep,body=raw.partition(b'\r\n\r\n')
 if not sep:raise ValueError('missing HTTP response headers')
 lines=head.split(b'\r\n');status=lines[0]
 if status not in (b'HTTP/1.1 200 OK',b'HTTP/1.1 404 Not Found',b'HTTP/1.1 400 Bad Request',b'HTTP/1.1 405 Method Not Allowed'):raise ValueError('ROM HTTP status')
 headers={}
 for line in lines[1:]:
  key,colon,value=line.partition(b':')
  if not colon or key.lower() in headers:raise ValueError('ROM header duplicate/format')
  headers[key.lower()]=value.strip()
 if headers.get(b'connection')!=b'close' or headers.get(b'cache-control')!=b'no-store':raise ValueError('ROM close/no-store policy')
 if int(headers[b'content-length'])!=len(body):raise ValueError('ROM Content-Length')
 if b'transfer-encoding' in headers:raise ValueError('ROM unexpected transfer encoding')
 return int(status.split()[1]),body

class Relay(socketserver.ThreadingMixIn,socketserver.TCPServer):
 allow_reuse_address=True;daemon_threads=False;block_on_close=True;request_queue_size=4
 def __init__(self,port,factory,output,armed=False):
  self.output=Path(output);self.output.mkdir(parents=True,exist_ok=True)
  self.armed=armed;self.owner=threading.Lock();self.log_lock=threading.Lock();self.connections=threading.BoundedSemaphore(4);self.factory=factory;self.device=None
  super().__init__(('127.0.0.1',port),Handler)
 def process_request(self,request,address):
  if not self.connections.acquire(blocking=False):request.close();return
  try:super().process_request(request,address)
  except BaseException:self.connections.release();raise
 def process_request_thread(self,request,address):
  try:super().process_request_thread(request,address)
  finally:self.connections.release()
 def handle_error(self,request,client_address):pass
 def log(self,row):
  with self.log_lock:
   with (self.output/'relay.jsonl').open('a') as f:f.write(json.dumps(row)+'\n')
 def exchange(self,request):
  if not self.armed:raise ConnectionError('relay unarmed')
  try:
   if self.device is None:
    self.device=self.factory();self.device.hello()
   return self.device.exchange(request)
  except Exception:
   if self.device is not None:self.device.close()
   self.device=None
   # A later request gets a fresh handshake; never retry an uncertain request.
   raise
 def release(self):
  if self.device is not None:
   cleared=False
   try:self.device.clear();cleared=True
   except Exception:pass
   finally:self.device.close();self.device=None
   self.log({'event':'OWNER_RELEASED','cleared':cleared})

class Handler(socketserver.BaseRequestHandler):
 def fallback(self,status,message):
  body=(message+'\n').encode('ascii');raw=(f'HTTP/1.1 {status}\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: {len(body)}\r\n\r\n').encode()+body
  try:self.request.settimeout(3);self.request.sendall(raw)
  except OSError:pass
 def handle(self):
  deadline=time.monotonic()+5;data=bytearray()
  try:
   while b'\r\n\r\n' not in data:
    remaining=deadline-time.monotonic()
    if remaining<=0:raise TimeoutError()
    self.request.settimeout(remaining);part=self.request.recv(min(512,MAX_REQUEST+1-len(data)))
    if not part:return
    data.extend(part)
    if len(data)>MAX_REQUEST:return self.fallback('431 Request Header Fields Too Large','Request too large')
   raw=bytes(data[:data.index(b'\r\n\r\n')+4])
  except (TimeoutError,OSError):return self.fallback('408 Request Timeout','Request header timeout')
  if not raw.startswith(b'GET '):return self.fallback('405 Method Not Allowed','Read-only GET relay')
  if not self.server.owner.acquire(blocking=False):return self.fallback('503 Service Unavailable','Genesis busy; one request at a time')
  request_id=uuid.uuid4().hex;start=time.monotonic();record={'event':'HTTP','relay_request_id':request_id,'request_bytes':len(raw),'request_sha256':hashlib.sha256(raw).hexdigest()}
  try:
   reply,meta=self.server.exchange(raw);status,body=response_parts(reply)
   # Persist only ROM-generated response bytes, never request headers/cookies.
   folder=self.server.output/'responses';folder.mkdir(exist_ok=True);path=folder/(request_id+'.http');path.write_bytes(reply)
   record.update(backend='genesis',status=status,**meta,response_file=str(path.name),response_bytes=len(reply),body_sha256=hashlib.sha256(body).hexdigest(),body_bytes=len(body))
   self.request.settimeout(3);self.request.sendall(reply) # no rewriting/additional headers
  except Exception:
   record.update(backend='relay',status=503,error='Genesis unavailable; no request retry')
   self.fallback('503 Service Unavailable','Genesis unavailable')
  finally:
   record['seconds']=time.monotonic()-start;self.server.log(record);self.server.owner.release()

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--port',type=int,default=8090);p.add_argument('--vendor',type=Path,required=True);p.add_argument('--device',default='/dev/ttyACM0');p.add_argument('--build',required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--armed',action='store_true',help='enable physical USB only after the N9 ROM is deployed');a=p.parse_args()
 if not 1024<=a.port<=65535:p.error('port must be1024..65535')
 if len(a.build)!=12 or any(c not in '0123456789abcdef' for c in a.build):p.error('exact12-digit build required')
 server=Relay(a.port,lambda:Client(a.vendor,a.device,a.output/'transport',a.build),a.output,a.armed)
 def stop(*_):threading.Thread(target=server.shutdown,daemon=True).start()
 signal.signal(signal.SIGINT,stop);signal.signal(signal.SIGTERM,stop)
 print(json.dumps({'role':'read-only Genesis HTTP byte relay','bind':server.server_address,'armed':a.armed,'build_required':a.build,'pid':os.getpid()}),flush=True)
 try:server.serve_forever(poll_interval=.2)
 finally:server.server_close();server.release();print('HTTP_RELAY_STOPPED_USB_RELEASED',flush=True)
if __name__=='__main__':main()

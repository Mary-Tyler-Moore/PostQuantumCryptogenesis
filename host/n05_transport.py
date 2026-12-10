"""N5 metadata-only client: every vendor transaction uses transient memfds.
No raw request/reply is written, including on errors or vendor exit0 ERROR.
"""
import binascii,os,signal,struct,subprocess,sys,time
from pathlib import Path
from n03_link import Client as Base
from n04_keys import wipe

class Client(Base):
    def call(self, command, kind=0,total=0,offset=0,payload=b'',expected_status=0,vendor_timeout=8):
        self.request_id+=1
        return self.request(command,self.request_id,self.token,kind,total,offset,payload,expected_status,vendor_timeout)

    def request(self,command,request_id,token=0,kind=0,total=0,offset=0,payload=b'',expected_status=0,vendor_timeout=8):
        if len(payload)>16 or vendor_timeout not in (8,30):raise ValueError('frame/deadline bound')
        wire=bytearray(40);raw=bytearray(41);diag=bytearray();fds=[];started=time.monotonic()
        struct.pack_into('>2sBBBBIIBBHHH',wire,0,b'\xc3\x5a',1,1,command,0,request_id,token,kind,len(payload),total,offset,0)
        memoryview(wire)[22:22+len(payload)]=payload
        struct.pack_into('>H',wire,38,binascii.crc_hqx(memoryview(wire)[:38],65535))
        row=dict(event='TRANSACTION',command=command,id=request_id,session=token,kind=kind,total=total,offset=offset,input_length=len(payload))
        try:
            for _ in range(3):
                fd=os.memfd_create('n05-transient',os.MFD_CLOEXEC);fds.append(fd);os.fchmod(fd,0o600)
            view=memoryview(wire);position=0
            while position<40:
                n=os.write(fds[0],view[position:])
                if n<=0:raise RuntimeError('write failed')
                position+=n
            if not os.path.exists(self.port) or not os.access(self.port,os.R_OK|os.W_OK):raise RuntimeError('endpoint unavailable')
            paths=[f'/proc/{os.getpid()}/fd/{f}' for f in fds]
            argv=[sys.executable,str(self.vendor/'edlink.py'),'.link','--port',self.port,'fifowr','--file',paths[0],'usbrd','--len','40','--tout',str(vendor_timeout*1000),'--file',paths[1]]
            with subprocess.Popen(argv,stdout=subprocess.DEVNULL,stderr=fds[2],start_new_session=True) as process:
                try:rc=process.wait(timeout=12 if vendor_timeout==8 else 35)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid,signal.SIGKILL);process.wait();raise RuntimeError('bounded timeout') from None
            if rc:raise RuntimeError('vendor process failed')
            size=os.fstat(fds[2]).st_size
            if size>65536:raise RuntimeError('diagnostic bound')
            diag=bytearray(size);os.lseek(fds[2],0,os.SEEK_SET);os.readv(fds[2],[diag])
            if b'ERROR:' in diag:raise RuntimeError('vendor ERROR')
            os.lseek(fds[1],0,os.SEEK_SET);n=os.readv(fds[1],[raw])
            if n!=40 or os.fstat(fds[1]).st_size!=40:raise RuntimeError('reply length')
            fields=struct.unpack_from('>2sBBBBIIBBHHH',raw)
            magic,version,typ,cmd,status,rid,session,rkind,length,rtotal,roffset,reserved=fields
            if magic!=b'\xc3\x5a' or version!=1 or typ!=2 or cmd!=command or rid!=request_id or reserved or length>16:raise RuntimeError('reply fields')
            if any(memoryview(raw)[22+length:38]) or binascii.crc_hqx(memoryview(raw)[:38],65535)!=struct.unpack_from('>H',raw,38)[0]:raise RuntimeError('reply integrity')
            if status!=expected_status:raise RuntimeError('unexpected protocol status')
            if status==0:
                wanted=int.from_bytes(memoryview(payload)[:4],'big') if command==1 else token
                if session!=wanted or (rkind,rtotal,roffset)!=(kind,total,offset):raise RuntimeError('reply binding')
            row.update(result='PASS',status=status,output_length=length)
            return bytearray(memoryview(raw)[22:22+length])
        except BaseException as error:
            row['result']='FAIL'
            allowed={'write failed','endpoint unavailable','bounded timeout','vendor process failed','diagnostic bound','vendor ERROR','reply length','reply fields','reply integrity','unexpected protocol status','reply binding'}
            row['error_category']=str(error) if isinstance(error,RuntimeError) and str(error) in allowed else type(error).__name__
            # Do not interpolate vendor output, bytes or caller objects.
            raise RuntimeError('N5 transaction failed; payloads redacted; no automatic operation retry') from None
        finally:
            wipe(wire);wipe(raw);wipe(diag)
            for fd in fds:
                try:
                    os.lseek(fd,0,os.SEEK_SET);os.write(fd,bytes(max(64,min(os.fstat(fd).st_size,65536))));os.ftruncate(fd,0)
                finally:os.close(fd)
            row['seconds']=time.monotonic()-started;self.log(row)

    def hello(self,offer=16):
        import secrets
        token=secrets.randbits(32) or 1
        while token==self.token:token=secrets.randbits(32) or 1
        payload=struct.pack('>IB',token,offer)
        reply=self.request(1,1,payload=payload)
        if struct.unpack('>BHH',reply)!=(16,0xffe2,1632):raise ValueError('N5 capabilities')
        self.token=token;self.request_id=1;self.chunk=16;self.last_request=None
        if self.call(8,kind=2).decode('ascii')!=self.build:raise ValueError('N5 build identity')

    def job_status(self,long=False):
        p=self.call(8,kind=3,vendor_timeout=30 if long else 8)
        handle,native,executed,job,policy,seeds,test=struct.unpack('>IIIBBBB',p)
        return dict(handle=handle,keygen_vb=native,keygen_executions=executed,job=job,policy=policy,seed_bytes=seeds)

    def kem_status(self):
        p=self.call(8,kind=4)
        native,executed,operation,status,loaded=struct.unpack('>IIBBB5x',p)
        return dict(kem_vb=native,kem_executions=executed,operation=operation,api_status=status,loaded=loaded)

    def generate(self,seed=None):
        if seed is None:ack=self.call(10,payload=b'\0')
        else:
            try:
                self.call(11)
                for offset in range(0,64,16):self.call(12,total=64,offset=offset,payload=memoryview(seed)[offset:offset+16])
                ack=self.call(13)
            finally:wipe(seed)
        handle=int.from_bytes(ack,'big');job=self.job_status(long=True)
        if job['handle']!=handle or job['job']!=4 or job['seed_bytes']:raise ValueError('key generation completion')
        return handle,job

    def upload(self,handle,kind,data):
        started=time.monotonic();self.call(15,kind,len(data),0,struct.pack('>I',handle))
        for offset in range(0,len(data),16):self.call(16,kind,len(data),offset,memoryview(data)[offset:offset+16])
        return time.monotonic()-started

    def download(self,handle,kind,length):
        started=time.monotonic();out=bytearray();self.call(5,kind,length,0,struct.pack('>I',handle))
        try:
            for offset in range(0,length,16):
                chunk=self.call(6,kind,length,offset,struct.pack('>I',handle))
                try:
                    if len(chunk)!=min(16,length-offset):raise ValueError('chunk length')
                    out.extend(chunk)
                finally:wipe(chunk)
            return out,time.monotonic()-started
        except BaseException:wipe(out);raise

    def operate(self,handle,command):
        self.call(command,payload=struct.pack('>I',handle))
        job=self.job_status(long=True)
        if job['job']!=4 or job['handle']!=handle:raise ValueError('KEM completion')
        return self.kem_status()

    def clear(self):
        self.call(7);s=self.job_status()
        if s['handle'] or s['job'] or s['policy'] or s['seed_bytes']:raise ValueError('retained state not cleared')
        self.log({'event':'STATE_CLEARED','handle':0,'job':0,'policy':0,'seed_bytes':0})

    def status(self):
        a=self.call(8);b=self.call(8,kind=1)
        completed,uptime,errors,rejects=struct.unpack('>IIII',a)
        free,stack,active,ready,chunk,used,total,cursor,pads=struct.unpack('>HHBBBBHHI',b)
        report=dict(event='STATUS',completed=completed,uptime_vb=uptime,errors=errors,tx_rejects=rejects,free_heap=free,stack=stack,active=active,ready=ready,chunk=chunk,parser_used=used,total=total,cursor=cursor,pad_edges=pads)
        self.log(report);return report

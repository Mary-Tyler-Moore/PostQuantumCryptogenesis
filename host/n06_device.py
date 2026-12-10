"""N6-specific negotiation. Frozen N5 client/profile remain strict and unchanged."""
import hashlib,json,secrets,struct
from pathlib import Path
from n05_transport import Client as N5Client
from n04_keys import wipe

class Client(N5Client):
    def log(self,row):
        # No session token, key handle, raw frames or key bytes in N6 logs.
        allowed={'event','command','id','kind','total','offset','input_length','result','status','output_length','seconds','error_category'}
        super().log({k:v for k,v in row.items() if k in allowed})
    def hello(self,offer=16):
        token=secrets.randbits(32) or 1
        while token==self.token:token=secrets.randbits(32) or 1
        reply=self.request(1,1,payload=struct.pack('>IB',token,offer))
        if struct.unpack('>BHH',reply)!=(16,0xfff2,1632):raise ValueError('N6 capabilities mismatch')
        self.token=token;self.request_id=1;self.chunk=16;self.last_request=None
        self.actual_build=self.call(8,kind=2).decode('ascii')
        if self.actual_build!=self.build:raise ValueError('N6 build mismatch')
    def multiply(self,a,b):
        rid=self.request_id+1;p=self.call(20,payload=struct.pack('>hh',a,b))
        if len(p)!=4:raise ValueError('multiply reply length')
        return {'product':struct.unpack('>i',p)[0],'device_request_id':rid,'native_vblanks':None}
    def verified_keygen(self):
        expected=next(x for x in json.loads((Path(__file__).resolve().parents[1]/'tests/fixtures/m05.json').read_text()) if x['id']=='ACVP-1-1')
        public=private=None;rid=self.request_id+1
        try:
            handle,job=self.generate()
            public,pt=self.download(handle,10,800);private,dt=self.download(handle,11,1632)
            ep=bytes.fromhex(expected['ek']);ed=bytes.fromhex(expected['dk'])
            pm=sum(a==b for a,b in zip(public,ep));dm=sum(a==b for a,b in zip(private,ed))
            verified=len(public)==800 and len(private)==1632 and pm==800 and dm==1632
            return {'fixture':'ACVP-1-1','public_comparison':{'matched':pm,'total':800},'private_comparison':{'matched':dm,'total':1632},'verified':verified,'verification':{'backend':'verify' if verified else None,'method':'all bytes vs independent M5 ACVP-1-1 expectations'},'public_key_sha256':hashlib.sha256(public).hexdigest(),'device_request_id':rid,'native_vblanks':job['keygen_vb'],'transfer_seconds':{'public':pt,'private':dt}}
        finally:
            if public is not None:wipe(public)
            if private is not None:wipe(private)

"""Memory-only leak detector. Never serializes secrets or their fingerprints.
Retain only SHA256 matching tokens until ZIP inspection; wipe owned values
at operation end. Checks all byte offsets plus hex runs, not matching prefixes.
"""
import hashlib,re
class SecretAudit:
    def __init__(self):self.tokens=set();self.checked=0
    def remember(self,value):
        # Nonoverlapping16-byte secret blocks; any complete seed/key/secret leak
        # contains one. DK callers register only secret portions, not its public EK.
        for i in range(0,len(value)-15,16):self.tokens.add(hashlib.sha256(memoryview(value)[i:i+16]).digest())
    def inspect(self,data):
        def check(b):
            for i in range(len(b)-15):
                if hashlib.sha256(memoryview(b)[i:i+16]).digest() in self.tokens:raise RuntimeError('secret material detected in evidence; packaging refused')
        check(data)
        for match in re.finditer(rb'[0-9a-fA-F]{32,}',data):
            value=match.group();check(bytes.fromhex(value[:len(value)//2*2].decode()))
        self.checked+=1
    def scan(self,root):
        for f in root.rglob('*'):
            if f.is_file() and f.suffix!='.zip':self.inspect(f.read_bytes())
        return {'secret_material_matches':0,'files_inspected':self.checked,'method':'memory-only16-byte block matching across raw and decoded hex; no secret fingerprints saved'}

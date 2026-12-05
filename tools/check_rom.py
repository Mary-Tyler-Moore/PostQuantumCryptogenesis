"""Validate the cartridge header, vectors and SGDK 2.11 XOR checksum."""
import hashlib,json,struct,sys
from functools import reduce
from operator import xor
from pathlib import Path
def inspect(path):
    b=path.read_bytes(); n=len(b)
    assert n>=512 and n%131072==0, 'ROM block size'
    assert b[256:272]==b'SEGA MEGA DRIVE ', 'Console header'
    assert b[0x120:0x150].rstrip()==b'CRYPTOGENESIS', 'Title'
    assert b[0x190:0x1A0].rstrip()==b'J', 'Three-button support'
    assert b[0x1F0:0x200].rstrip()==b'U', 'NTSC US region'
    sp,pc=struct.unpack_from('>II',b)
    assert sp%2==0 and 0xFF0000<=((sp-2)&0xFFFFFF)<=0xFFFFFF, 'Stack'
    assert pc%2==0 and 512<=pc<n, 'Reset'
    assert struct.unpack_from('>II',b,0x1A0)==(0,n-1), 'ROM extent'
    assert struct.unpack_from('>II',b,0x1A8)==(0xE0FF0000,0xE0FFFFFF), 'RAM extent'
    words=struct.unpack('>'+str(n//2)+'H',b)
    assert reduce(xor,words,0)==0, 'SGDK XOR checksum'
    return dict(bytes=n,sha256=hashlib.sha256(b).hexdigest(),initial_stack=hex(sp),reset_vector=hex(pc),region='U',checksum=hex(words[0x18E//2]))
if __name__=='__main__':print(json.dumps(inspect(Path(sys.argv[1])),indent=2))

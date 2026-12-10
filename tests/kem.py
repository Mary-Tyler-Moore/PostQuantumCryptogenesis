"""Final FIPS203 independent complete ciphertext/secret known answers."""
from pathlib import Path
import ctypes as C,json,subprocess,hashlib
P=Path(__file__).resolve().parents[1];B=P/'build/host';B.mkdir(parents=True,exist_ok=True)
subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC',*[str(P/f'src/portable/{n}.c') for n in ['kem','keygen','sampling','sponge','sponge_phases','ntt','polynomial','encoding']],'-o',str(B/'kem.so')],check=True)
l=C.CDLL(str(B/'kem.so'));ptr=C.c_void_p;size=C.c_size_t
l.kem_encaps.argtypes=[ptr,size,ptr,size,ptr,size,ptr,size,ptr];l.kem_decaps.argtypes=[ptr,size,ptr,size,ptr,size,ptr]
w=(C.c_uint64*640)();c=(C.c_uint8*768)();k=(C.c_uint8*32)();other=(C.c_uint8*32)();checks=0
buf=lambda h:C.create_string_buffer(bytes.fromhex(h))
def compare(name,field,a,b):
 global checks
 assert len(a)==len(b)
 for i,(x,y) in enumerate(zip(a,b)):
  assert x==y,f'{name} {field} offset{i}: expected{y:02x} actual{x:02x}'
  checks+=1
j=json.loads((P/'tests/fixtures/m07.json').read_text())
for t in j['cases']:
 f=t['function']
 if f=='encapsulation':
  assert l.kem_encaps(c,768,k,32,buf(t['ek']),800,buf(t['m']),32,w)==0
  compare(t['id'],'ciphertext',bytes(c),bytes.fromhex(t['c']));compare(t['id'],'secret',bytes(k),bytes.fromhex(t['k']))
 elif f=='decapsulation':
  assert l.kem_decaps(k,32,buf(t['dk']),1632,buf(t['c']),768,w)==0;compare(t['id'],'secret',bytes(k),bytes.fromhex(t['k']))
 elif f=='encapsulationKeyCheck':
  # NIST negatives can have nonstandard length; actual length is validated first.
  n=len(bytes.fromhex(t['ek']));status=l.kem_encaps(c,768,k,32,buf(t['ek']),n,buf('00'*32),32,w);assert (status==0)==t['testPassed']
 elif f=='decapsulationKeyCheck':
  n=len(bytes.fromhex(t['dk']));status=l.kem_decaps(k,32,buf(t['dk']),n,buf('00'*768),768,w);assert (status==0)==t['testPassed']
lab=j['lab'];key=json.loads((P/'tests/fixtures/m05.json').read_text())[0];ek=buf(key['ek']);dk=buf(key['dk'])
assert l.kem_encaps(c,768,k,32,ek,800,buf(lab['m']),32,w)==0
compare('LAB','ciphertext',bytes(c),bytes.fromhex(lab['c']));compare('LAB','secret',bytes(k),bytes.fromhex(lab['k']))
assert l.kem_decaps(other,32,dk,1632,buf(lab['c']),768,w)==0;compare('host-to-target','secret',bytes(other),bytes(k))
assert l.kem_decaps(other,32,dk,1632,buf(lab['modified_c']),768,w)==0;compare('MODIFIED','secret',bytes(other),bytes.fromhex(lab['modified_k']))
# All lengths rejected before pointer reads; correct-size null pointers rejected.
for bad in [0,1,767,769,799,801,1631,1633]:
 if bad!=768:assert l.kem_encaps(None,bad,None,32,None,800,None,32,w)==1
 if bad!=1632:assert l.kem_decaps(None,32,None,bad,None,768,w)==1
for n in [0,31,33,799,801]:
 assert l.kem_encaps(c,768,k,32,None,n,None,32,w)==1
for n in [0,767,769]:assert l.kem_decaps(k,32,None,1632,None,n,w)==1
assert l.kem_encaps(c,768,k,31,ek,800,buf(lab['m']),32,w)==1
assert l.kem_encaps(c,768,k,32,ek,800,buf(lab['m']),31,w)==1
assert l.kem_decaps(k,31,dk,1632,buf(lab['c']),768,w)==1
assert l.kem_decaps(k,32,dk,1632,None,768,w)==1
bad=bytearray(bytes.fromhex(key['ek']));bad[0]=1;bad[1]=(bad[1]&240)|13 # coefficient3329
assert l.kem_encaps(c,768,k,32,C.create_string_buffer(bytes(bad)),800,buf(lab['m']),32,w)==2
bad=bytearray(bytes.fromhex(key['dk']));bad[1568]^=1
assert l.kem_decaps(k,32,C.create_string_buffer(bytes(bad)),1632,buf(lab['c']),768,w)==2
assert not any(bytes(w))
print(f'M7 PASS: {checks} independent byte comparisons;25 official encapsulations,10 decapsulations,20 key checks; input validation and full modified-fixture secret PASS')

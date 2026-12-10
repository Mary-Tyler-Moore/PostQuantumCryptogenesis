"""Full final-FIPS203 ML-KEM-512 keyGen group; no external reference needed."""
import ctypes as C,json,pathlib,subprocess,hashlib
root=pathlib.Path(__file__).resolve().parents[1];out=root/'build/host';out.mkdir(parents=True,exist_ok=True)
sources=['keygen','encoding','polynomial','ntt','sampling','sponge','sponge_phases']
subprocess.run(['cc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-shared','-fPIC',*[str(root/f'src/portable/{s}.c') for s in sources],'-o',str(out/'keygen.so')],check=True)
lib=C.CDLL(str(out/'keygen.so'));U=C.c_uint8;W=C.c_uint16
lib.lab_keygen.argtypes=[C.c_void_p]*5;lib.keygen_snapshot.argtypes=[C.c_void_p,W,W,W,W,C.c_void_p,C.c_void_p]
lib.lab_compare.argtypes=[C.c_void_p,C.c_void_p,W];lib.lab_compare.restype=W
lib.lab_clear.argtypes=[C.c_void_p,C.c_size_t]
# uint64_t allocation provides natural alignment on both host ABIs.
ws=(C.c_uint64*512)();ek=(U*800)();dk=(U*1632)();snap=(W*256)();checks=0
cases=json.loads((root/'tests/fixtures/m05.json').read_text())
def field(key,i):
 if key=='ek':return 't_hat' if i<768 else 'rho'
 return 's_hat' if i<768 else 'ek' if i<1568 else 'H(ek)' if i<1600 else 'z'
def compare(case,key,actual,expected):
 global checks
 for i,(a,b) in enumerate(zip(actual,expected)):
  if a!=b:raise AssertionError(f"{case} {key} {field(key,i)} offset {i}: expected {b:02x}, actual {a:02x}")
  checks+=1
 return True
previous=None
for case in cases:
 d=(U*32).from_buffer_copy(bytes.fromhex(case['d']));z=(U*32).from_buffer_copy(bytes.fromhex(case['z']))
 lib.lab_keygen(ek,dk,d,z,ws)
 for k,a in [('ek',ek),('dk',dk)]:compare(case['id'],k,bytes(a),bytes.fromhex(case[k]))
 assert not any(bytes(ws)[:3626]);assert bytes(dk)[768:1568]==bytes(ek);assert bytes(dk)[1568:1600]==hashlib.sha3_256(ek).digest();assert bytes(dk)[1600:]==bytes(z)
 if case['id']=='NATIVE-Z1':assert previous==(bytes(ek),bytes(dk)[:1600])
 previous=bytes(ek),bytes(dk)[:1600]
 if 'snapshots' not in case:continue
 expected=case['snapshots']
 for st,name in enumerate(['s','s_ntt','e','e_ntt','matrix','product','sum','public']):
  for comp in range(2):
   for col in (range(2) if st==4 else [0]):
    lib.keygen_snapshot(snap,st,comp,comp,col,d,ws)
    want=expected[name][comp][col] if st==4 else expected[name][comp]
    assert list(snap)==want,(case['id'],name,comp,col);checks+=256
 # Browsing/replay cannot mutate generated outputs. Rerun and compare again.
 lib.lab_keygen(ek,dk,d,z,ws)
 compare(case['id'],'ek',bytes(ek),bytes.fromhex(case['ek']));compare(case['id'],'dk',bytes(dk),bytes.fromhex(case['dk']))
 assert expected['matrix'][0][1][0]!=expected['matrix'][1][0][0]
# Full-comparison failure path: mutate an EXPECTED byte in a disposable copy.
for k,a,n,offset in [('ek',ek,800,767),('dk',dk,1632,1600)]:
 expected=(U*n).from_buffer_copy(bytes(a));expected[offset]^=1
 assert lib.lab_compare(a,expected,n)==n-1
 try:compare('CORRUPTED-EXPECTED',k,bytes(a),bytes(expected))
 except AssertionError as e:print('Expected rejection:',e)
 else:raise AssertionError('Corruption accepted')
lib.lab_clear(ws,C.sizeof(ws));lib.lab_clear(ek,800);lib.lab_clear(dk,1632);lib.lab_clear(snap,512)
assert not any(bytes(ws)+bytes(ek)+bytes(dk)+bytes(snap))
print(f'M5 PASS: {len(cases)-2} official ML-KEM-512 cases + 2 independent native cases; {checks} byte/coefficient comparisons; replay, z isolation, corruption and clearing PASS')

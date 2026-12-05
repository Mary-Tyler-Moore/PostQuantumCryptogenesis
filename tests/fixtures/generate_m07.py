from pathlib import Path
import json,hashlib,subprocess,argparse
P=Path(__file__).resolve().parents[2]
a=argparse.ArgumentParser(description='Regenerate pinned M7 answers using external pinned ACVP files and host-only native driver.')
a.add_argument('--prompt',type=Path,required=True);a.add_argument('--expected',type=Path,required=True);a.add_argument('--reference-driver',type=Path,required=True)
args=a.parse_args();manifest=json.loads((P/'tests/fixtures/m07-provenance.json').read_text())
for n,f in [('prompt.json',args.prompt),('expectedResults.json',args.expected)]:assert hashlib.sha256(f.read_bytes()).hexdigest()==manifest['files'][n]['sha256'],n
p=json.loads(args.prompt.read_text());e=json.loads(args.expected.read_text());answers={(g['tgId'],t['tcId']):t for g in e['testGroups'] for t in g['tests']};cases=[]
for g in p['testGroups']:
 if g['parameterSet']!='ML-KEM-512':continue
 for t in g['tests']:cases.append(dict(id=f"ACVP-{g['tgId']}-{t['tcId']}",tgId=g['tgId'],function=g['function'],**t,**{k:v for k,v in answers[g['tgId'],t['tcId']].items() if k!='tcId'}))
key=json.loads((P/'tests/fixtures/m05.json').read_text())[0];msg=bytes(range(32));ek=bytes.fromhex(key['ek']);dk=bytes.fromhex(key['dk'])
ref=args.reference_driver.resolve();ctk=subprocess.check_output([str(ref),'enc'],input=ek+msg);c,k=ctk[:768],ctk[768:];assert subprocess.check_output([str(ref),'dec'],input=dk+c)==k
modified=bytearray(c);modified[17]^=0x80;expected=subprocess.check_output([str(ref),'dec'],input=dk+modified);assert expected==hashlib.shake_256(bytes.fromhex(key['z'])+modified).digest(32)
lab=dict(id='KEM-ACVP-1-1',key_fixture=key['id'],m=msg.hex(),c=c.hex(),k=k.hex(),modified_offset=17,modified_xor=128,modified_c=modified.hex(),modified_k=expected.hex(),fingerprints=[hashlib.sha3_256(k).hexdigest()[:16]]*2)
(P/'tests/fixtures/m07.json').write_text(json.dumps(dict(cases=cases,lab=lab),indent=2)+'\n')
meta={k:manifest[k] for k in ['repository','revision','files']};meta.update(standard='Final FIPS203 2024-08-13; M4 errata review applies',case_groups={str(g['tgId']):dict(function=g['function'],cases=[t['tcId'] for t in g['tests']]) for g in p['testGroups'] if g['parameterSet']=='ML-KEM-512'},reference='mlkem-native v2.1.0 4d69d6b0358e678e3a694ea1bb8404a41770f68e, host only',modified_expected='Pinned independent decapsulation, also agrees with hashlib SHAKE256(z||modified c), 32 bytes',license='NIST-ACVP-NOTICE.txt; existing M5 notice retained',fixture_sha256=hashlib.sha256((P/'tests/fixtures/m07.json').read_bytes()).hexdigest())
(P/'tests/fixtures/m07-provenance.json').write_text(json.dumps(meta,indent=2)+'\n')
def arr(h):return '{'+','.join(str(x) for x in bytes.fromhex(h))+'}'
s='#ifndef CRYPTOGENESIS_M07_FIXTURES_H\n#define CRYPTOGENESIS_M07_FIXTURES_H\n#include <stdint.h>\n/* Complete independent lab answers; provenance tests/fixtures/m07-provenance.json. */\n'
for name,h in [('m07_m',lab['m']),('m07_c',lab['c']),('m07_k',lab['k']),('m07_modified_k',lab['modified_k'])]:s+=f'static const uint8_t {name}[{len(h)//2}]='+arr(h)+';\n'
s+='#endif\n';(P/'src/portable/m07_fixtures.h').write_text(s);print('Pinned',len(cases),'official cases plus independent lab and modified-ciphertext answers')

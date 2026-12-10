"""Explicit host-only optional reference build. No downloads or ROM dependency."""
import argparse,hashlib,json,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--reference',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args()
revision='4d69d6b0358e678e3a694ea1bb8404a41770f68e'
assert subprocess.check_output(['git','-C',str(a.reference),'rev-parse','HEAD'],text=True).strip()==revision
assert not subprocess.check_output(['git','-C',str(a.reference),'diff','HEAD','--','mlkem'])
a.out.mkdir(parents=True,exist_ok=False)
project=Path(__file__).resolve().parents[1]
flags=['cc','-std=c99','-O2','-DMLK_CONFIG_PARAMETER_SET=512','-DMLK_CONFIG_NAMESPACE_PREFIX=ref','-DMLK_CONFIG_NO_RANDOMIZED_API','-DMLK_CONFIG_SERIAL_FIPS202_ONLY','-I'+str((a.reference/'mlkem').resolve())]
source=str((a.reference/'mlkem/mlkem_native.c').resolve())
commands=[flags+['-shared','-fPIC',source,'-o',str((a.out/'reference.so').resolve())],flags+[str(project/'host/n05_reference_driver.c'),source,'-o',str((a.out/'reference-driver').resolve())]]
for cmd in commands:subprocess.run(cmd,check=True)
report=dict(revision=revision,version='v2.1.0',commands=commands,configuration='portable, serial FIPS202, no randomized API; explicit derand inputs',sha256={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in a.out.iterdir()})
(a.out/'reference-build.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))

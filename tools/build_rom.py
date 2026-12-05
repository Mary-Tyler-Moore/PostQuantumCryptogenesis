"""Fresh, isolated scientific-display ROM build. No timestamps enter the ROM."""
import argparse,hashlib,json,os,shutil,struct,subprocess
from pathlib import Path
from functools import reduce
from operator import xor
from setup import PROJECT,setup,sha
from check_rom import inspect
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--toolchain-root',type=Path,default=PROJECT/'.tools/genesis')
p.add_argument('--out',type=Path,default=PROJECT/'build/m01-plotter-review');a=p.parse_args()
root=a.toolchain_root.resolve();out=a.out.resolve()
assert out != PROJECT and out != root
# Never delete existing directories. A fresh destination is required.
assert not out.exists(), 'Output exists; choose a fresh --out directory'
setup(root,PROJECT/'.tools/downloads')
inputs=sorted([*PROJECT.glob('src/**/*.c'),*PROJECT.glob('src/**/*.h'),*PROJECT.glob('tools/*.py'),PROJECT/'tools/sgdk-lock.json',PROJECT/'Makefile'])
h=hashlib.sha256()
for f in inputs:h.update(str(f.relative_to(PROJECT)).encode()+b'\0'+f.read_bytes()+b'\0')
h.update((root/'receipt.json').read_bytes());identity=h.hexdigest()[:12]
out.mkdir(parents=True);stage=out/'project';shutil.copytree(PROJECT/'src',stage/'src')
(stage/'src/build_id.h').write_text('#define BUILD_ID "'+identity+'"\n')
env=dict(os.environ,PATH=str(root/'mars/m68k-elf/bin')+os.pathsep+os.environ['PATH'])
# SGDK headers use anonymous aggregates. Only the adapter uses -fms-extensions.
# Compile the shared source separately under strict ISO C99, without LTO.
flags=['-std=c99','-pedantic','-Wall','-Wextra','-Werror','-O2','-m68000','-ffreestanding','-fno-builtin','-fstack-usage']
objects=[]
for source in sorted(PROJECT.glob('src/portable/*.c')):
    obj=out/(source.stem+'.o');objects.append(str(obj))
    subprocess.run(['m68k-elf-gcc',*flags,'-c',str(source),'-o',str(obj)],env=env,check=True)
    (stage/'src/portable'/source.name).unlink()
(stage/'extra.mk').write_text('OBJS += '+' '.join(objects)+'\nLIBGCC := -Wl,-Map,out/rom.map -lgcc\n')
command=['make','-f',str(root/'sdk/makefile.gen'),'-f','extra.mk','OUT=out','EXTRA_FLAGS=-std=c99 -fstack-usage','release']
with (out/'build.log').open('w') as log:
    result=subprocess.run(command,cwd=stage,env=env,stdout=log,stderr=subprocess.STDOUT)
if result.returncode:raise RuntimeError((out/'build.log').read_text())
rom=bytearray((stage/'out/rom.bin').read_bytes())
# Publish a minimal cartridge identity without the SDK sample's SRAM declaration.
for start,end,value in [(0x110,0x120,b'                '),(0x120,0x150,b'CRYPTOGENESIS'),(0x150,0x180,b'CRYPTOGENESIS'),(0x180,0x18E,b'GM 00000000-00'),(0x190,0x1A0,b'J'),(0x1B0,0x1BC,b''),(0x1C8,0x1F0,b'M1 SCIENTIFIC DISPLAY'),(0x1F0,0x200,b'U')]:rom[start:end]=value.ljust(end-start,b' ')
struct.pack_into('>II',rom,0x1A0,0,len(rom)-1)
rom[0x18E:0x190]=b'\0\0';struct.pack_into('>H',rom,0x18E,reduce(xor,struct.unpack('>'+str(len(rom)//2)+'H',rom),0))
(out/'Cryptogenesis.bin').write_bytes(rom)
for name in ('rom.out','rom.map','symbol.txt'):shutil.copyfile(stage/'out'/name,out/name)
for name,args in [('disassembly.txt',['-d',str(out/'rom.out')]),('sections.txt',['-h','-f',str(out/'rom.out')])]:
    (out/name).write_bytes(subprocess.check_output(['m68k-elf-objdump',*args],env=env))
report=inspect(out/'Cryptogenesis.bin');report.update(build_id=identity,inputs={str(f.relative_to(PROJECT)):sha(f) for f in inputs},command=command)
(out/'rom.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))

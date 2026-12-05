"""Install checksum-pinned tools on Linux x86_64. Python 3.12 or newer."""
import argparse, hashlib, json, os, platform, subprocess, tarfile
from pathlib import Path
PROJECT=Path(__file__).resolve().parents[1]
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def setup(root,cache):
    lock=json.loads((PROJECT/'tools/sgdk-lock.json').read_text())
    receipt=root/'receipt.json'
    if receipt.exists():
        record=json.loads(receipt.read_text())
        assert record['lock']==sha(PROJECT/'tools/sgdk-lock.json'), 'Tool lock changed'
        for name,value in record['files'].items():
            assert sha(root/name)==value, 'Installed tool changed: '+name
        return
    assert platform.machine()=='x86_64' and platform.system()=='Linux'
    assert not root.exists(), 'Choose an empty tool root'
    cache.mkdir(parents=True,exist_ok=True)
    for key in ('marsdev','sgdk','blastem'):
        entry=lock[key]; archive=cache/entry['archive']
        if not archive.exists():
            subprocess.run(['curl','-fL','--retry','2',entry['url'],'-o',str(archive)],check=True)
        assert sha(archive)==entry['sha256'], 'Archive checksum mismatch: '+key
    root.mkdir(parents=True)
    with tarfile.open(cache/lock['marsdev']['archive']) as t:
        t.extractall(root,members=[m for m in t if m.name=='mars/m68k-elf' or m.name.startswith('mars/m68k-elf/')],filter='data')
    for key in ('sgdk','blastem'):
        with tarfile.open(cache/lock[key]['archive']) as t: t.extractall(root,filter='data')
    (root/'SGDK-2.11').rename(root/'sdk')
    env=dict(os.environ,PATH=str(root/'mars/m68k-elf/bin')+os.pathsep+os.environ['PATH'])
    assert subprocess.check_output(['m68k-elf-gcc','-dumpfullversion'],env=env,text=True).strip()=='13.1.0'
    with (root/'sdk-build.log').open('w') as log:
        for target in ('clean','release'):
            subprocess.run(['make','-f','makelib.gen','-j4',target],cwd=root/'sdk',env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
    names=['mars/m68k-elf/bin/m68k-elf-gcc','sdk/lib/libmd.a','sdk/makefile.gen','sdk/common.mk','sdk/md.ld','sdk/src/boot/sega.s','blastem64-1.0.0/blastem']
    receipt.write_text(json.dumps({'lock':sha(PROJECT/'tools/sgdk-lock.json'),'files':{n:sha(root/n) for n in names}},indent=2)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--root',type=Path,default=PROJECT/'.tools/genesis');p.add_argument('--cache',type=Path,default=PROJECT/'.tools/downloads');a=p.parse_args()
    setup(a.root.resolve(),a.cache.resolve());print('SGDK 2.11 / GCC 13.1.0 / BlastEm ready')

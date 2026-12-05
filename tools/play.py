"""Launch the diagnostic in a local, isolated BlastEm configuration."""
import argparse,os,shutil
from pathlib import Path
PROJECT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--rom',type=Path,default=PROJECT/'build/m01-plotter-review/Cryptogenesis.bin')
p.add_argument('--emulator-dir',type=Path,default=PROJECT/'.tools/genesis/blastem64-1.0.0')
p.add_argument('--captures',type=Path,default=PROJECT/'build/captures')
a=p.parse_args();rom=a.rom.resolve();assert rom.is_file()
base=PROJECT/'build/play';base.mkdir(parents=True,exist_ok=True)
local=base/'emulator';shutil.copytree(a.emulator_dir,local,dirs_exist_ok=True)
a.captures=a.captures.resolve();a.captures.mkdir(parents=True,exist_ok=True)
cfg=(a.emulator_dir/'default.cfg').read_text()
for old,new in [('scaling linear','scaling nearest'),('sync_source audio','sync_source video'),('gl on','gl off'),('aspect 4:3','aspect 10:7'),('1 gamepad6.1','1 gamepad3.1'),('top 2\n','top 11\n'),('bottom 1\n','bottom 8\n'),('screenshot_path $HOME','screenshot_path '+str(a.captures)),('save_path $USERDATA/blastem/$ROMNAME','save_path '+str(base/'saves/$ROMNAME'))]:cfg=cfg.replace(old,new)
# Keep debugger shortcuts away from a first-time controller check.
cfg='\n'.join(line for line in cfg.split('\n') if not any(action in line for action in ('ui.vdp_debug_mode','ui.enter_debugger','ui.plane_debug','ui.vram_debug','ui.cram_debug','ui.compositing_debug','ui.oscilloscope')))
(local/'default.cfg').write_text(cfg)
(base/'config').mkdir(exist_ok=True)
env=dict(os.environ,XDG_CONFIG_HOME=str(base/'config'),SDL_AUDIODRIVER='dummy')
command=[str(local/'blastem'),'-g','-r','U',str(rom),'640','448']
print('Arrows, A/S/D = pad A/B/C, Enter = Start. Silent playback.',flush=True)
os.execvpe(command[0],command,env)

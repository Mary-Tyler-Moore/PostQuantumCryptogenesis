"""Scheduler invariants with a gated test device. Physical tests are separate."""
import tempfile,sys,threading,time,struct,unittest
from pathlib import Path
from types import SimpleNamespace
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'host'))
from lab_server import Hub,Error,GRAPHICS
class Device:
 def __init__(self):self.mutations=0;self.angle=0;self.gate=None
 def hello(self):pass
 def heartbeat(self):pass
 def close(self):pass
 def bulk(self,c,p):
  if c==53:return struct.pack('>IHHH6x',1000,4000,1700,2560)
  assert c in (31,34)
  self.mutations+=1
  if self.gate:self.gate.wait(3)
  self.angle=(self.angle+(8*p[0] if c==31 else -8))%256
  return struct.pack('>32hHHIII',*([128,64]*16),self.angle,p[-1],1000,self.mutations,0)
class Scheduler(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory();root=Path(self.tmp.name);self.d=Device();self.h=Hub(SimpleNamespace(output=root,visits=root/'visits.db',build='0123456789ab'),lambda:self.d,warm_pages=());self.h.worker.start();self.wait(lambda:self.h.online)
 def tearDown(self):self.h.stop.set();self.h.worker.join(4);self.h.db.close();self.tmp.cleanup()
 def wait(self,p):
  end=time.monotonic()+4
  while time.monotonic()<end:
   if p():return
   time.sleep(.01)
  self.fail('deadline')
 def enqueue(self,t,n):return self.h.enqueue(t,n,0,dict(step=1,plane=0),self.h.session)
 def test_browsing_dedup_order_and_session(self):
  self.h.actor('a',True);self.h.actor('a',True);self.h.actor('b',True)
  for _ in range(10):self.h.view_for('b')
  self.assertEqual(self.d.mutations,0);self.assertEqual(self.h.view_for('a')['visits'],2)
  self.h.control('a','take');r=self.enqueue('a',1);self.assertEqual(r['job'],self.enqueue('a',1)['job'])
  self.enqueue('a',2);self.enqueue('a',3);self.wait(lambda:self.h.metrics['completed']==3);self.assertEqual(self.d.mutations,3)
  with self.assertRaises(Error):self.enqueue('b',1)
  with self.assertRaises(Error):self.h.enqueue('a',4,0,dict(step=1,plane=0),'stale')
  self.assertEqual(self.d.mutations,3)
 def test_counter_survives_restart_and_stage_guard(self):
  self.h.actor('same-browser',True);self.assertEqual(self.h.view_for('same-browser')['visits'],1)
  args=self.h.args;self.h.stop.set();self.h.worker.join(4);self.h.db.close()
  self.h=Hub(args,lambda:self.d,warm_pages=());self.h.worker.start();self.wait(lambda:self.h.online)
  self.h.actor('same-browser',True);self.assertEqual(self.h.view_for('same-browser')['visits'],1)
  self.h.control('same-browser','take');self.h.kem_epoch=self.h.epoch;self.h.cache[7]={'data':{'stage':2}}
  before=self.h.metrics['hardware_actions']
  with self.assertRaises(Error):self.h.perform(dict(scene=7,params={'op':1},epoch=self.h.epoch))
  self.assertEqual(self.h.metrics['hardware_actions'],before);self.assertEqual(self.d.mutations,0)
 def test_handoff_waits_for_inflight_and_queue_bounded(self):
  self.d.gate=threading.Event();self.h.control('a','take');self.enqueue('a',1);self.wait(lambda:self.h.active is not None)
  self.h.control('b','take');self.h.control('c','take');self.h.control('a','release');self.assertEqual(self.h.holder,'a')
  self.d.gate.set();self.wait(lambda:self.h.holder=='b');self.h.control('b','release');self.assertEqual(self.h.holder,'c')
  for n in range(64):self.h.control('w'+str(n),'take')
  with self.assertRaises(Error) as e:self.h.control('overflow','take')
  self.assertEqual(e.exception.status,429);self.assertEqual(len(self.h.waiters),64)
 def test_navigation_is_owned_deduplicated_and_does_not_step(self):
  self.h.control('a','take');self.enqueue('a',1);self.wait(lambda:self.h.metrics['completed']==1)
  angle=self.h.cache[0]['data']['angle']
  r=self.h.enqueue('a',2,0,None,self.h.session,navigation=True)
  self.wait(lambda:self.h.metrics['completed']==2)
  self.assertEqual(self.h.cache[0]['data']['angle'],angle)
  self.assertEqual(self.h.cache[0]['params'],dict(step=0,plane=0))
  self.assertEqual(r['job'],self.h.enqueue('a',2,0,None,self.h.session,navigation=True)['job'])
  for page in (7,8,9):
   with self.assertRaises(Error) as e:self.h.enqueue('a',3,page,None,self.h.session,navigation=True)
   self.assertEqual(e.exception.status,400)
  with self.assertRaises(Error) as e:self.h.enqueue('spectator',1,0,None,self.h.session,navigation=True)
  self.assertEqual(e.exception.status,403);self.assertEqual(self.d.mutations,2)

class Warmup(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory();root=Path(self.tmp.name);self.d=Device();self.calls=[];self.gate=None
  self.h=Hub(SimpleNamespace(output=root,visits=root/'visits.db',build='0123456789ab'),lambda:self.d)
  def draw(j):
   self.calls.append((j['scene'],j['source']))
   if self.gate:self.gate.wait(3)
   return dict(scene=j['scene'])
  self.h.perform=draw
 def tearDown(self):self.h.stop.set();self.h.worker.join(4);self.h.db.close();self.tmp.cleanup()
 def wait(self,p):
  end=time.monotonic()+4
  while time.monotonic()<end:
   if p():return
   time.sleep(.01)
  self.fail('warmup deadline')
 def test_all_graphics_once_without_crypto_or_poll_mutation(self):
  self.h.worker.start();self.wait(lambda:self.h.metrics['completed']==len(GRAPHICS))
  self.assertEqual(self.calls,[(s,'startup') for s in GRAPHICS])
  self.assertEqual(set(self.h.cache),set(GRAPHICS))
  self.assertFalse(set((7,8,9))&set(self.h.cache))
  for _ in range(20):self.h.view_for('spectator')
  time.sleep(.1);self.assertEqual(len(self.calls),len(GRAPHICS))
  self.assertEqual(self.h.cache[6]['params'],dict(mode=0,shift=0,size=8,seed=0,edges=1))
 def test_control_turn_pauses_warmup_and_navigation_has_priority(self):
  self.gate=threading.Event();self.h.worker.start();self.wait(lambda:self.h.active is not None)
  self.assertEqual(self.h.control('a','take')['role'],'waiting')
  self.assertIsNone(self.h.holder);self.gate.set();self.wait(lambda:self.h.holder=='a')
  time.sleep(.1);self.assertEqual(self.calls,[(0,'startup')])
  self.h.enqueue('a',1,4,None,self.h.session,navigation=True);self.wait(lambda:self.h.metrics['completed']==2)
  time.sleep(.1);self.assertEqual(self.calls,[(0,'startup'),(4,'navigation')])
  self.h.control('a','release');self.wait(lambda:len(self.h.cache)==len(GRAPHICS))
  self.assertEqual([s for s,source in self.calls].count(4),1)
  self.assertNotIn(7,self.h.cache)
if __name__=='__main__':unittest.main()

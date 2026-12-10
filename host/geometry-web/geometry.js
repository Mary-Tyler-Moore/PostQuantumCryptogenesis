'use strict';
const order=[0,6,4,5,2,7,8,9,10,11,12,13,14];
const graphics=new Set(order.filter(s=>s<7||s>=10));
const names={0:'TESSERACT',6:'B6 PATTERN LAB',4:'3D CUBIC GRID',5:'6D CUBE',2:'B6 LATTICE PATCH',7:'M7 KEY EXCHANGE',8:'M6 KEY GEOMETRY',9:'M4 NTT INSPECTOR',10:'DENSE LINES',11:'CLIPPED LINES',12:'SCATTERED POINTS',13:'QUEUE SATURATION',14:'PENDING VIEW SWITCHES'};
const descriptions={0:'The Motorola 68000 projects the vertices. Your browser draws the lines.',6:'The 68000 applies the B6 window or seed orbit and projects each point.',4:'The 68000 rotates and projects the cubic grid. Your browser adds the glow.',5:'The 68000 projects 64 vertices. Colors identify the selected rotation axes.',2:'The 68000 selects and projects the 61-point B6 lattice patch.',7:'The 68000 runs ML-KEM-512 and compares all 32 secret bytes. Disposable fixture.',8:'The 68000 derives s, e and t and projects them at one absolute scale. Disposable fixture.',9:'The 68000 executes the selected NTT stage and records its butterfly.',10:'The 68000 builds dense lines and uploads tiles to the CRT.',11:'The 68000 clips lines to the plot surface and uploads tiles.',12:'The 68000 scatters deterministic points and uploads tiles.',13:'The 68000 rewrites queued tiles while keeping DMA snapshots stable.',14:'The 68000 replaces views while renderer uploads are pending.'};
const $=s=>document.querySelector(s),svg=$('#drawing'),ns='http://www.w3.org/2000/svg';
let controlsKey='',codeKey='';
let scene=({'/key-exchange':7,'/key-geometry':8,'/ntt':9})[location.pathname]??0,state=null,follow=false,running=false,lastEvent=-1,busy=false,code={},seq=Number(localStorage.getItem('cgseq')||0),desired={},outbox=[],sending=false,message='';
const axes=(dim,plane)=>{let pairs=[];for(let i=1;i<=dim;i++)for(let j=i+1;j<=dim;j++)pairs.push([i,j]);return pairs[plane];};
const defaults=id=>id===0||id===4||id===5?{step:0,plane:0}:id===2?{edges:1}:id===6?{mode:0,shift:0,size:8,seed:0,edges:1}:id===7?{op:0}:id===8?{point:32,layer:0}:id===9?{inverse:0,stage:0,butterfly:0}:{};
function params(){return desired[scene]??(desired[scene]=defaults(scene));}
async function api(path,data){const r=await fetch(path,{method:data?'POST':'GET',headers:data?{'Content-Type':'application/json'}:{},body:data?JSON.stringify(data):undefined,signal:AbortSignal.timeout(8000)});const body=await r.json();if(!r.ok){const e=new Error(body.error||'Request failed');e.status=r.status;throw e;}return body;}
function element(tag,attrs,parent=$('#edges')){const e=document.createElementNS(ns,tag);for(const [k,v]of Object.entries(attrs))e.setAttribute(k,v);parent.append(e);return e;}
function line(x1,y1,x2,y2,color,width=1,parent){return element('line',{x1,y1,x2,y2,stroke:color,'stroke-width':width},parent);}
function current(){return state?.pages?.[String(scene)];}
function render(){
 const r=current(),d=r?.data;$('#scene-name').textContent=names[scene];$('#section').textContent=scene<7?'GEOMETRY':scene<10?'CRYPTOGRAPHY':'GRAPHICS TESTS';$('#explain').textContent=descriptions[scene];
 $('#edges').replaceChildren();$('#glow').replaceChildren();$('#kem-result').hidden=true;svg.removeAttribute('hidden');$('#empty').hidden=!!r;
 const waiting=graphics.has(scene)&&state?.online!==false;
 $('#empty').textContent=waiting?'Drawing on Genesis…':state?.online===false?'Genesis offline.':'No confirmed result for this boot.';
 $('#receipt').textContent=message||(r?`${r.backend==='genesis'?'Physical Genesis':''} · Job ${r.job}${d.native_vb!==undefined?' · '+d.native_vb+' native VBlanks':''} · ${state?.latest?.event===r.event?'CRT confirmed':'Last confirmed for this boot'}`:waiting?'Drawing on Genesis…':'No confirmed result for this boot. Take control to compute.');
 if(state?.active&&state.active.scene!==scene)$('#receipt').textContent=(r?`Last confirmed job ${r.job} for this boot`:'No result for this boot')+` · CRT computing ${names[state.active.scene]} · job ${state.active.job}`;
 $('#readout').textContent='';
 if(d){
  if(scene<=6){
   svg.setAttribute('viewBox','0 0 360 330');const scale={0:9.25,6:2.65,4:4.08,5:2.65,2:2.65}[scene];const point=p=>[180+(p[0]-128)*scale,165+(p[1]-64)*scale];
   let edges=d.edges;if(scene===0){edges=[];for(let i=0;i<16;i++)for(let b=0;b<4;b++)if(!(i&(1<<b)))edges.push([i,i|(1<<b)]);}
   const pair=scene===5?axes(6,d.plane):null;
   if(scene!==2||d.visible)for(const [i,j]of edges||[]){const a=point(d.vertices[i]),b=point(d.vertices[j]);let c='#557da5',w=1;
    if(scene===0){c=(i^j)===8?'#d77ad9':i&8?'#efb25d':'#48d8eb';w=2;}
    if(scene===5)c=(i^j)===(1<<(pair[0]-1))?'#48d8eb':(i^j)===(1<<(pair[1]-1))?'#efb25d':'#557da5';
    if(scene===4){c='#48edff';const glow=line(...a,...b,'#286aff',2.5,$('#glow'));glow.setAttribute('filter','url(#neon)');w=1.2;}
    line(...a,...b,c,w);
   }
   if(scene===2||scene===6)for(const [i,p]of d.vertices.entries()){const [cx,cy]=point(p);element('circle',{cx,cy,r:2.5,fill:d.colors?.[i]===3?'#d77ad9':'#48d8eb'});}
   if(scene===6)for(const p of d.departures||[]){const [x,y]=point(p.xy);element('rect',{x:x-4,y:y-4,width:8,height:8,fill:'none',stroke:'#efb25d'});}
   $('#readout').textContent=scene===6?`${d.point_count} ${d.mode?'seed vertices':'points'} · Shift ${d.shift} · Size ${d.size}/8`:scene===2?`${d.point_count} points · ${d.visible?d.edge_count+' edges':'edges hidden'}`:`${scene===0?['X–W','X–Y'][d.plane]:axes(scene===4?3:6,d.plane).join('–')} · ${d.angle}/256 turn`;
  }else if(scene===7){svg.setAttribute('hidden','');$('#kem-result').hidden=false;$('#kem-result').innerHTML=`<span class="muted">${d.fixture}</span><br>Generate ${d.keys_ok?'PASS':'WAIT'} · Encap ${d.stage>=2?(d.enc_ok?'PASS':'FAIL'):'WAIT'}<br>Decap ${d.stage===3?(d.dec_ok?'PASS':'FAIL'):'WAIT'} · <span class="cyan">${d.stage===3?d.matches+'/32 match':'secrets stay on console'}</span>${d.stage===3?'<br><span class="cyan">ENC '+d.enc_fingerprint+'</span><br><span class="amber">DEC '+d.dec_fingerprint+'</span>':''}`;$('#readout').textContent=d.stage>=2?'Ciphertext checked against independent m07_c':'Deterministic disposable laboratory session';
 }else if(scene===8){svg.setAttribute('viewBox','0 0 256 128');for(let l=0;l<3;l++)for(const [i,p]of d.layers[l].entries()){element('circle',{cx:p[0],cy:p[1],r:l===0?1:1.5,fill:['#48d8eb','#d77ad9','#efb25d'][l]});if(i===d.point&&l===d.layer)element('rect',{x:p[0]-3,y:p[1]-3,width:6,height:6,fill:'none',stroke:'#fff'});}$('#readout').textContent=`ACVP-1-1 · ${d.reused?'Reused checked keys':'Regenerated checked fixture'}\nPoint ${d.point} · component ${d.component} · indices ${d.start}–${d.start+7}\n${d.coefficients.join(' ')}\ns cyan · e magenta · t amber · shared 32 units/px`;
  }else if(scene===9){svg.setAttribute('viewBox','0 0 256 128');for(let i=0;i<256;i++)line(i,127,i,127-d.coefficients[i]*127/3328,i===d.first?'#48d8eb':i===d.second?'#efb25d':'#557da5');line(d.first,0,d.first,127,'#48d8eb');line(d.second,0,d.second,127,'#efb25d');$('#readout').innerHTML=`<span class="cyan">i${d.first}: ${d.before[0]} → ${d.after[0]}</span> · <span class="amber">i${d.second}: ${d.before[1]} → ${d.after[1]}</span><br>Twiddle ${d.twiddle} · canonical 0–3328${d.inverse&&d.ntt_stage===6?' · includes /128':''}`;
  }else{svg.setAttribute('viewBox','0 0 64 32');const colors=['#070a10','#48d8eb','#efb25d','#d77ad9','#557da5'];for(let i=0;i<2048;i++){const c=parseInt(d.pixels[i],16);if(c)element('rect',{x:i%64,y:Math.floor(i/64),width:1,height:1,fill:colors[c]||'#fff'});}$('#readout').textContent=`CRT renderer: ${d.done&&!d.pending?'complete':'building'} · step ${d.step}\n${d.pending} dirty tiles · sampled from Genesis framebuffer`;}
 }
 controls();showCode();
}
function button(text,fn,command=true,attrs={}){const b=document.createElement('button');b.textContent=text;b.onclick=fn;for(const[k,v]of Object.entries(attrs))b.setAttribute(k,v);if(command)b.disabled=state?.role!=='controlling'||!state?.online||outbox.length>=32;return b;}
function row(...items){const r=document.createElement('div');r.className='row';for(const x of items)r.append(x);$('#controls').append(r);return r;}
function text(s,cls){const e=document.createElement('span');e.textContent=s;if(cls)e.className=cls;return e;}
function change(k,v){params()[k]=v;send(params());}
function controls(){
 const p=params(),d=current()?.data;const key=JSON.stringify([scene,p,state?.role,state?.online,outbox.length>=32,running,d?.plane,d?.point_count]);if(key===controlsKey)return;controlsKey=key;
 $('#controls').replaceChildren();
 if([0,4,5].includes(scene)){
  row(button('|◀',()=>send({...p,step:-1})),button(running?'PAUSE':'RUN',()=>{running=!running;if(running)animate();else controls();}),button('▶|',()=>send({...p,step:1})),button('Compute',()=>send({...p,step:0})));
  if(scene===0)row(button('X–W',()=>change('plane',0),true,{'aria-pressed':String((d?.plane??p.plane)===0)}),button('X–Y',()=>change('plane',1),true,{'aria-pressed':String((d?.plane??p.plane)===1)}));
  else{const pair=axes(scene===4?3:6,d?.plane??p.plane);row(button('◀',()=>change('plane',(p.plane+(scene===4?2:14))%(scene===4?3:15))),text('PLANE'),text(String(pair[0]),scene===5?'cyan':''),text('–'),text(String(pair[1]),scene===5?'amber':''),button('▶',()=>change('plane',(p.plane+1)%(scene===4?3:15))));}
 }else if(scene===6){
  row(button('WINDOW',()=>change('mode',0)),button('SEEDS',()=>change('mode',1)),text(d?`${d.point_count} points`:''));
  if(!p.mode){row(button('◀',()=>change('shift',Math.max(-4,p.shift-1))),text('SHIFT'),button('▶',()=>change('shift',Math.min(4,p.shift+1))),button('−',()=>change('size',Math.max(6,p.size-1))),text('SIZE'),button('+',()=>change('size',Math.min(10,p.size+1))));const r=row(button('RESET',()=>{desired[6]=defaults(6);send(params());}),text('STAY','cyan'),text('ARRIVE','magenta'),text('LEAVE','amber'));r.classList.add('legend');}
  else row(button('◀ SEED',()=>change('seed',(p.seed+3)%4)),text(String(p.seed+1)),button('SEED ▶',()=>change('seed',(p.seed+1)%4)),button(p.edges?'EDGES ON':'EDGES OFF',()=>change('edges',1-p.edges)));
 }else if(scene===2)row(button(p.edges?'EDGES ON':'EDGES OFF',()=>change('edges',1-p.edges)),button('Compute',()=>send(p)));
 else if(scene===7)row(button('Generate',()=>send({op:0})),button('Encapsulate',()=>send({op:1})),button('Decapsulate',()=>send({op:2})));
 else if(scene===8){row(button('◀',()=>change('point',(p.point+63)%64)),text('Point '+p.point),button('▶',()=>change('point',(p.point+1)%64)),button('Point 32',()=>change('point',32)));row(button('s',()=>change('layer',0)),button('e',()=>change('layer',1)),button('t',()=>change('layer',2)),button('Compute',()=>send(p)));}
 else if(scene===9){row(button(p.inverse?'INVERSE':'FORWARD',()=>{p.inverse=1-p.inverse;p.stage=0;send(p);}),button('◀ STAGE',()=>change('stage',Math.max(0,p.stage-1))),text(String(p.stage)),button('STAGE ▶',()=>change('stage',Math.min(6,p.stage+1))));row(button('◀',()=>change('butterfly',(p.butterfly+127)%128)),text('Butterfly '+p.butterfly),button('▶',()=>change('butterfly',(p.butterfly+1)%128)),button('Compute',()=>send(p)));}
 else row(button('Replay',()=>send({})));
}
function showCode(){const v=code[String(scene)];$('#code').hidden=!v;if(v&&codeKey!==scene+':'+v.build){codeKey=scene+':'+v.build;$('#code-file').textContent=v.file+' · '+v.function+' · build '+v.build;$('#code-text').textContent=v.text;}}
function navigate(dir){running=false;follow=false;scene=order[(order.indexOf(scene)+dir+order.length)%order.length];message='';$('#code').open=false;
 if(graphics.has(scene)){desired[scene]={...(current()?.params||defaults(scene))};if([0,4,5].includes(scene))desired[scene].step=0;}
 render();if(graphics.has(scene)&&state?.role==='controlling'&&state.online){outbox.push({scene,device_session:state.device_session,navigation:true});drain();}}
$('#next').onclick=()=>navigate(1);$('#previous').onclick=()=>navigate(-1);
$('#control').onclick=async()=>{try{state=await api('/api/control',{action:state?.role==='controlling'||state?.role==='waiting'?'release':'take'});update();}catch(e){message=e.message;render();}};
$('#follow').onclick=()=>{follow=!follow;running=false;if(follow&&state?.latest)scene=state.latest.scene;message='';update();};
function update(){
 if(state.role!=='controlling')running=false;
 $('#role').textContent='System76: '+(state.role==='waiting'?'WAIT #'+state.waiting_position:state.role.toUpperCase());$('#control').textContent=state.role==='controlling'?'Release':state.role==='waiting'?'Leave queue':'Take control';$('#follow').setAttribute('aria-pressed',String(follow));$('#online').textContent=state.online?'ONLINE':'OFFLINE';
 $('#stats').textContent=`Visits ${state.visits} · Online now ${state.online_now} · Genesis uptime ${state.uptime_vb===null?'—':Math.floor(state.uptime_vb/60)+'s'}`;
 if(follow&&state.latest)scene=state.latest.scene;
 if(!state.online)message='Genesis offline. Old results invalidated.';
 else if(state.active)message=`Physical Genesis computing job ${state.active.job}…`;
 else if(message.startsWith('Physical Genesis')||message.startsWith('Genesis offline'))message='';
 render();
}
async function send(p){if(state?.role!=='controlling')return;running=running&&[0,4,5].includes(scene);outbox.push({scene,params:{...p},device_session:state.device_session});controls();drain();}
async function drain(){if(sending)return;sending=true;while(outbox.length){const action=outbox[0];if(!action.seq){const allocate=()=>{seq=Math.max(seq,Number(localStorage.getItem('cgseq')||0))+1;localStorage.setItem('cgseq',seq);action.seq=seq;};if(navigator.locks)await navigator.locks.request('cg-action-sequence',allocate);else allocate();}
 try{const r=await api(action.navigation?'/api/navigate':'/api/action',action.navigation?{seq:action.seq,scene:action.scene,device_session:action.device_session}:action);message=`Job ${r.job} ${r.status}`;if(r.status!=='complete'){while(true){const j=await api('/api/job',{seq:action.seq});if(['complete','failed','cancelled'].includes(j.status)){if(j.status!=='complete'&&!(action.navigation&&j.status==='cancelled'))throw new Error(j.error||j.status);break;}await new Promise(r=>setTimeout(r,350));}}message='';outbox.shift();}
 catch(e){if(e.status===429||!e.status&&['TimeoutError','TypeError'].includes(e.name)){await new Promise(r=>setTimeout(r,500));continue;}message=e.message;if(outbox[0]===action)outbox.shift();running=false;}
 }sending=false;controls();}
async function animate(){controls();while(running&&state?.role==='controlling'){if(!sending&&!outbox.length){send({...params(),step:1});}await new Promise(r=>setTimeout(r,150));}controls();}
async function poll(){try{state=await api('/api/state');update();}catch(e){running=false;if(state){state={...state,online:false,role:'watching',pages:{},latest:null};message='Relay unavailable. Live results invalidated.';update();}else $('#online').textContent='OFFLINE';}setTimeout(poll,650);}
async function start(){try{code=await(await fetch('/code.json')).json();if(navigator.locks)await navigator.locks.request('cg-visit',()=>api('/api/visit',{}));else await api('/api/visit',{});poll();}catch(e){message=e.message;render();setTimeout(start,2000);}}
render();start();

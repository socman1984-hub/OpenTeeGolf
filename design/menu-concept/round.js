// Self-contained design demo. No game or device settings are read or written.
const $ = q => document.querySelector(q)
const stage = $('#stage'), overlay = $('#overlay'), options = $('#options')
const pars = [4,4,3,5,3,4,3,5,4,4,5,4,4,3,5,4,3,4]
const settings = [
 ['Ruler','Units','Imperial','Metric'],
 ['Flag','Green speed','Course default','Stimp 9','Stimp 10','Stimp 11'],
 ['Sun','Course conditions','Weather','Soft','Normal','Firm'],
 ['Volume2','Ball sounds','80%','100%','60%','40%','Off'],
 ['Keyboard','Keyboard hints','On','Off']
]
const cameras = [
 ['Video','Before each shot','Behind the ball','Tee view'],
 ['SwitchCamera','Ball in flight','Follow ball','Broadcast','Stationary'],
 ['Target','Aim marker','On','Off'],
 ['Eye','Ball on screen','Normal','Large','Small'],
 ['Layers','Putting view','Low','Overhead']
]
const prefs = {}
let active = 'round', dialog = '', lastFocus, hole = 2
function fit(){stage.style.transform='translate(-50%, -50%) scale('+Math.min(innerWidth/1600, innerHeight/900)+')'}
fit()
addEventListener('resize',fit)
function drawIcons(){
 document.querySelectorAll('[data-icon]').forEach(node=>{
  const shapes=icons[node.dataset.icon].map(([tag,props])=>'<'+tag+' '+Object.entries(props).filter(([key])=>key!=='key').map(([key,value])=>key+'="'+value+'"').join(' ')+'/>').join('')
  node.outerHTML='<svg aria-hidden="true" width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">'+shapes+'</svg>'
 })
}
const icon = id => '<i data-icon="'+id+'"></i>'
const btn = (id,word,primary=false) => '<button data-open="'+id+'" class="'+(primary?'primary':'outline')+'">'+word+'</button>'
function switchTab(name){
 active=name
 document.querySelectorAll('[data-tab]').forEach(b=>{
  if(b.dataset.tab===name)b.setAttribute('aria-current','page')
  else b.removeAttribute('aria-current')
 })
 $('#home').hidden=name!=='round'
 options.hidden=name==='round'
 if(options.hidden)return
 const title={camera:'Camera',settings:'Settings',monitor:'Launch monitor'}[name]
 let rows
 if(name==='monitor'){
  rows='<div class="option"><label>'+icon('RadioTower')+'Mevo+</label>Preview mode</div><p>In the game, check your connection and device status here.</p>'
 }else{
  rows=(name==='camera'?cameras:settings).map(([ic,label,...items])=>'<div class="option"><label for="'+ic+'">'+icon(ic)+label+'</label><select id="'+ic+'" data-setting="'+label+'">'+items.map(item=>'<option '+(prefs[label]===item?'selected':'')+'>'+item+'</option>').join('')+'</select></div>').join('')
 }
 options.innerHTML='<div class="eyebrow">'+icon('Pause')+'Round paused</div><h1>'+title+'</h1><div class="content">'+rows+'</div><div class="actions">'+btn('resume','Resume round',true)+btn('back','Back to round')+'</div>'
 drawIcons()
}
function nine(start){
 const cells=pars.slice(start,start+9)
 const row=(label,values,total,tag='td')=>'<tr><'+tag+'>'+label+'</'+tag+'>'+values.map((v,i)=>'<'+tag+(start+i===0?' class="current"':'')+'>'+v+'</'+tag+'>').join('')+'<'+tag+'>'+total+'</'+tag+'></tr>'
 return '<table>'+row('Hole',cells.map((v,i)=>start+i+1),start?'In':'Out','th')+row('Par',cells,cells.reduce((a,b)=>a+b))+row('You',cells.map(()=>'–'),'–')+'</table>'
}
function close(){
 dialog=''
 overlay.hidden=true
 overlay.innerHTML=''
 stage.classList.remove('playing')
 for(const el of document.querySelectorAll('header,#home,#options'))el.inert=false
 if(lastFocus?.isConnected)lastFocus.focus({preventScroll:true})
}
function show(name){
 if(name==='back'){switchTab('round');return}
 if(name==='close'){close();return}
 if(!dialog)lastFocus=document.activeElement
 dialog=name
 overlay.hidden=false
 for(const el of document.querySelectorAll('header,#home,#options'))el.inert=true
 if(name==='resume'){
  stage.classList.add('playing')
  overlay.innerHTML=btn('close',icon('Pause')+'Return to pause menu')
 }else{
  let title,body,buttons='',wide=false
  if(name==='score'){
   title='Scorecard';wide=true
   body='<p>Majestic Springs &nbsp; · &nbsp; Par 71 &nbsp; · &nbsp; Blue tees</p>'+nine(0)+nine(9)
  }else if(name==='fly'){
   title='Hole 1 flyover';wide=true
   body='<img src="art/round-flyover.jpg" alt="Aerial preview of the first hole at Majestic Springs">'
   buttons=btn('close','Back to round',true)
  }else if(name==='change'){
   title='Change hole'
   body='<p>Choose a hole. Hole 1 will be left unscored.</p><div class="holes">'+pars.map((n,i)=>'<button '+(i===0?'disabled ':'')+'data-hole="'+(i+1)+'" aria-pressed="'+(hole===i+1)+'">'+(i+1)+'<span>Par '+n+'</span></button>').join('')+'</div>'
   buttons=btn('close','Cancel')+btn('preview','Go to hole '+hole,true)
  }else if(name==='finish'){
   title='Finish hole 1?'
   body='<p>Review the estimated score before moving to the next tee.</p><div class="option">Strokes taken<b>0</b></div><div class="option">Estimated strokes remaining<b>4</b></div><div class="option">Penalty stroke<b>+1</b></div><div class="option">Estimated score<b>5 · Bogey</b></div>'
   buttons=btn('close','Cancel')+btn('preview','Finish hole',true)
  }else if(name==='exit'){
   title='Exit to main menu?'
   body='<p>Leave your round at Majestic Springs and return to Play?</p>'
   buttons=btn('close','Stay in round')+btn('preview','Exit to menu',true)
  }else{
   title='Preview only'
   body='<p>This mockup leaves your actual round and scores untouched.</p>'
   buttons=btn('close','Back to round',true)
  }
  overlay.innerHTML='<section role="dialog" aria-modal="true" aria-label="'+title+'" class="panel '+(wide?'wide':'')+'"><div class="between"><h3>'+title+'</h3><button data-open="close" aria-label="Close">'+icon('X')+'</button></div>'+body+(buttons?'<div class="tools">'+buttons+'</div>':'')+'</section>'
 }
 drawIcons()
 overlay.querySelector('button').focus({preventScroll:true})
}
stage.addEventListener('click',e=>{
 const b=e.target.closest('button')
 if(e.target===overlay)return close()
 if(!b)return
 if(b.dataset.tab)switchTab(b.dataset.tab)
 if(b.dataset.open)show(b.dataset.open)
 if(b.dataset.hole){
  hole=Number(b.dataset.hole)
  for(const el of document.querySelectorAll('[data-hole]'))el.setAttribute('aria-pressed',el===b)
  overlay.querySelector('[data-open="preview"]').textContent='Go to hole '+hole
 }
})
options.addEventListener('change',e=>{
 prefs[e.target.dataset.setting]=e.target.value
 document.querySelectorAll('.dist').forEach(el=>el.textContent=prefs.Units==='Metric'?'343 m':'375 yd')
})
addEventListener('keydown',e=>{
 if(e.key==='Escape')dialog?close():active==='round'?show('resume'):switchTab('round')
})
drawIcons()

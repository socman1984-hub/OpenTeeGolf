// Offline design prototype. All selections last only for this preview session.
const stage = document.querySelector('#stage')
function fit(){stage.style.transform='translate(-50%,-50%) scale('+Math.min(innerWidth/1600,innerHeight/900)+')'}
window.onresize=fit
fit()
const icon=(name,size=23,stroke=1.8)=>'<svg width="'+size+'" height="'+size+'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round" stroke-width="'+stroke+'">'+icons[name].map(([tag,o])=>'<'+tag+' '+Object.entries(o).filter(([k])=>k!=='key').map(([k,v])=>k+'="'+v+'"').join(' ')+'/>').join('')+'</svg>'
const courses=[
 ['Pebble Beach','California, USA','Monterey County, California',72,6700],
 ['Banff Springs','Alberta, Canada','Banff, Alberta',71,6638],
 ['Augusta National','Georgia, USA','Augusta, Georgia',72,6967],
 ['Old Course','St Andrews, Scotland','St Andrews, Scotland',72,5698],
 ['Majestic Springs','Ohio, USA','Clinton County, Ohio',71,null]
]
const people=['Alex Morgan','Sam Lee','Jordan Clark']
const avatar=(i=0)=>'<span class="avatar '+['','sam','jo'][i]+'">'+people[i].split(' ').map(x=>x[0]).join('')+'</span>'
const pages=['play','setup','library','practice','history','players','settings','builder','pause']
let screen=pages.includes(location.hash.slice(1))?location.hash.slice(1):'play'
const query=new URLSearchParams(location.search)
let layout=query.get('view')==='map'
let id=query.get('course')==='majestic'?4:0,active=[0],favorites=[1,2],online=false,filter=0,profile=0,category=0,overlay='',practice=false
const btn=(a,t,c='',label='')=>'<button type="button" data-action="'+a+'" class="'+c+'" '+(label?'aria-label="'+label+'" title="'+label+'"':'')+'>'+t+'</button>'
const art=i=>i===4?'<div class="art majestic"><img alt="" src="art/majestic.jpg"></div>':'<div class="art '+(i>0?'quad q'+i:'')+'"><img alt="" src="art/'+(i===-1?'range':i===0?'coast':'courses')+'.png"></div>'
const link=(a,t,i)=>btn(a,icon(i,21)+t,'textlink')
const arrow=icon('ArrowRight',24)
const down=icon('ChevronDown',18)
const next=icon('ChevronRight',21)
const rule='<span class="rule"></span>'
const settings={
 'Game format':['Flag','Stroke play','Stableford','Match play','Skins','Best ball','Scramble','Alternate shot'],
 'Holes':['Map','18 holes','Front 9','Back 9'],
 'Tees':['CircleDot','Blue','White','Black','Red'],
 'Pin position':['MapPin','Saturday','Sunday','Thursday','Friday'],
 'Weather':['Sun','Calm and sunny','Live weather','Breezy','Windy','Overcast','Fog','Rain','Storm','Changing','Custom wind'],
 'Putting':['Target','Auto-putt · 10 ft','Auto-putt · 6 ft','Auto-putt · 15 ft','Auto-putt · 20 ft','Gimmes','Putt everything'],
 'Handicaps':['Gauge','Off','On'],
 'Starting hole':['FlagTriangleRight',...Array.from({length:18},(_,i)=>'Hole '+(i+1))],
 'Display mode':['Monitor','Borderless','Full screen','Windowed'],
 'Monitor':['Tv','1 · Projector','2 · Desktop'],
 'Resolution':['Maximize2','1920 × 1080','2560 × 1440','3840 × 2160'],
 'Graphics quality':['Sparkles','High','Epic','Medium','Low'],
 'Frame rate':['Gauge','60 fps','90 fps','120 fps','Unlimited'],
 'Vertical sync':['SwitchCamera','On','Off'],
 'Render resolution':['Eye','100%','90%','75%','50%'],
 'Picture brightness':['Sun','100%','110%','120%','90%'],
 'Target distance':['Target','150 yd','100 yd','200 yd','Random'],
 'Shots':['CircleDot','10 shots','5 shots','15 shots','20 shots']
}
let values={}
const val=k=>values[k]||settings[k][1]
const yard=()=>Math.round(courses[id][4]*({Blue:1,White:.906,Black:1.06,Red:.82}[val('Tees')])).toLocaleString('en-US')
const bits=()=>'<div class="bits"><span class="line">'+icon('Flag',21)+'18 holes</span>'+rule+'Par '+courses[id][3]+rule+'<span class="line">'+(id===4?icon('CircleDot',19)+val('Tees')+' tees':icon('Ruler',22)+yard()+' yd')+'</span></div>'
const locationTag=()=>'<div class="eyebrow">'+icon('MapPin',20)+courses[id][2]+'</div>'
const mark=`<svg width="56" height="54" viewBox="0 0 60 58" fill="var(--lime)">
<path d="M25 35V3h3l24 8-24 9v14z"/>
<path d="M1 39c11 1 15-7 28-7 10 0 17 9 30-1-9 14-18 13-30 9-11-4-17 6-28-1Zm6 8c9 2 15-7 26-3 8 3 13 4 22-1-13 17-22 3-34 7-7 2-10 0-14-3Z"/>
<circle cx="14" cy="23" r="3.7"/><circle cx="6" cy="29" r="2"/></svg>`
function header(){
 const nav=[['play','Play'],['practice','Practice'],['history','History'],['builder','Course builder'],['more','More '+down]]
 return '<header>'+btn('play',mark+'<b>BIG SPLASH<span>GOLF</span></b>','brand')+'<nav>'+nav.map(([k,v])=>btn(k,v,(k===screen||k==='play'&&['setup','library'].includes(screen)||k==='more'&&screen==='players')?'on':'')).join('')+'</nav><div class="row actions push">'+btn('monitor','<i></i>Mevo+','signal','Launch monitor connected')+rule+btn('settings',icon('Settings',26),screen==='settings'?'lime':'','Settings')+btn('players',avatar(profile)+down,'','Players and clubs')+'</div></header>'
}
function tile(i,selected=false){
 const thumb=i===4&&layout?'<div class="art mapThumb"><img alt="" src="art/majestic-layout.svg"></div>':art(i)
 return btn('course:'+i,thumb+'<span class="copy"><strong>'+courses[i][0]+'</strong><small>'+courses[i][1]+'</small></span>'+(selected?'<span class="badge">'+icon('Check',18,3)+'</span>':''),'tile '+(selected?'selected':''))
}
function play(){
 const showMap=id===4&&layout
 const picture=showMap?'<div class="art topo"><img alt="Majestic Springs course layout" src="art/majestic-layout.svg"></div><div class="wash"></div><small class="mapcredit">© OpenStreetMap contributors · USGS 3DEP · Canopy © Meta &amp; WRI</small>':art(id)+'<div class="wash"></div>'
 const view=id===4?btn('layout',icon(showMap?'Mountain':'Map',23)+(showMap?'Course view':'Course map'),'btn'):''
 return picture+'<div class="hero">'+locationTag()+'<h1>'+courses[id][0]+'</h1>'+bits()+'<div class="row">'+btn('setup','Set up round'+arrow,'btn primary')+btn('quick',icon('Play',21)+'Quick play','btn','Start with the current round settings')+view+btn('favorite',icon('Heart',25),'btn square '+(favorites.includes(id)?'liked':''),'Toggle favorite')+'</div></div>'+
 '<div class="weather row">'+icon('Sun',25)+'68°F'+rule+icon('Wind',24)+'4 mph NW</div><div class="shelf"><div class="spread"><h3>Recently played</h3>'+link('library','Course library','LayoutGrid')+'</div><div class="tiles">'+courses.map((c,i)=>tile(i,id===i)).join('')+'</div></div>'
}
const segment=(prefix,options,idx)=>'<div class="segment">'+options.map((v,i)=>btn(prefix+':'+i,v,i===idx?'on':'')).join('')+'</div>'
const choice=k=>btn('pick:'+k,icon(settings[k][0],26)+'<span><small>'+k+'</small><b>'+(k==='Tees'?'<i class="tee" style="background:'+({Blue:'#69a9ff',Red:'#ff7765',Black:'#020b07',White:'white'}[val(k)])+'"></i>':'')+val(k)+'</b></span>'+down,'choice')
const heading=(t,r='')=>'<div class="spread pagehead"><h1>'+t+'</h1>'+r+'</div>'
function setup(){
 return '<div class="page">'+heading('Round setup',segment('online',['Local play',icon('Globe',20)+'Online'],+online))+
 '<div class="split"><section class="box cover">'+art(id)+'<div class="wash"></div><div class="content">'+locationTag()+'<h2>'+courses[id][0]+'</h2>'+bits()+btn('library',icon('LayoutGrid',19)+'Change course','btn sm')+'</div></section>'+
 '<div class="form"><div><div class="spread"><h4>Players</h4>'+btn('players','Manage players'+next,'back')+'</div><div class="row players">'+active.map(i=>btn('roster',avatar(i)+people[i],'btn')).join('')+btn('roster',icon('Plus',20)+(active.length===people.length?'Edit':'Add player'),'btn add')+'</div></div>'+
 '<div><div class="spread" style="margin:8px 0 16px"><h4 style="margin:0">Round options</h4>'+link('advanced','More options','SlidersHorizontal')+'</div><div class="formGrid">'+Object.keys(settings).slice(0,6).map(choice).join('')+'</div></div>'+
 '<div class="spread bottom">'+btn('play',icon('ArrowLeft')+'Back to play','back')+btn('start',(online?'Host round':'Start round')+arrow,'btn primary')+'</div></div></div></div>'
}
const contour='<svg class="contour" width="330" height="310" viewBox="-165 -155 330 310" fill="none" stroke="currentColor">'+Array.from({length:24},(_,i)=>'<path transform="scale('+(0.15+i*.075)+')" vector-effect="non-scaling-stroke" d="M-41-27C-52-62-21-96 29-86S59-44 79-23S85 33 49 48S15 105-22 86S-99 66-72 33S-32 3-41-27Z"/>').join('')+'</svg>'
const games=[['Target','Target practice','Hit a series of targets'],['FlagTriangleRight','Closest to the pin','Land near the flag'],['Zap','Long drive','Go for distance'],['Gamepad2','Putt-putt','Play a miniature course'],['CircleDot','Golf bocce'],['Box','Knock-down'],['Crosshair','Balloon pop'],['CircleDot','Hoops'],['Target','Sink the boats'],['Gauge','Exactly 21']]
function practicePage(){
 return art(-1)+'<div class="wash"></div><div class="hero practice"><div class="eyebrow">'+icon('Crosshair',22)+'Free practice</div><h1>Driving range</h1><p>Warm up, dial in your distances, and review<br>the numbers behind each shot.</p><div class="row">'+btn('range','Start practice'+arrow,'btn primary')+btn('onCourse',icon('Flag',22)+'On a course','btn')+btn('saved',icon('History',21)+'Saved shots','btn')+'</div></div>'+
 '<div class="shelf"><div class="spread"><h3>Range games</h3>'+btn('games','All games'+arrow,'textlink')+'</div><div class="rail">'+games.slice(0,4).map(([i,n,t],j)=>btn('game:'+j,icon(i,35)+contour+'<span><strong>'+n+'</strong><small>'+t+'</small></span>'+ '<span class="push">'+icon('ArrowUpRight')+'</span>','mode')).join('')+'</div></div>'
}
function render(){
 const views={play,setup,practice:practicePage,history:()=>historyPage(),library:()=>library(),settings:()=>settingsPage(),players:()=>players(),builder:()=>builder(),pause:()=>pause()}
 stage.innerHTML=(screen==='pause'?'':header())+views[screen]()+(overlay?modal():'')
 for(const title of stage.querySelectorAll('.hero h1, .cover h2, .pauseMenu h1'))if(title.textContent.length>14)title.classList.add('long')
}


function library(){
 const list=courses.map((c,i)=>[c,i]).filter(([c,i])=>!filter||favorites.includes(i))
 return '<div class="page">'+heading('Course library','<div class="row">'+btn('import',icon('FolderOpen')+'Load shared','btn sm')+btn('builder',icon('Plus')+'New course','btn sm')+'</div>')+
 '<div class="split library"><div><div class="row"><label class="search row" style="flex:1">'+icon('Search')+'<input id="find" placeholder="Search by course or place"></label>'+segment('filter',['All',icon('Heart',18)+'Favorites'],filter)+'</div><div class="courses">'+list.map(([c,i])=>btn('select:'+i,'<span class="thumb">'+art(i)+'</span><span>'+c[0]+'<small>'+c[1]+'</small></span><span class="push dim">Par '+c[3]+'</span>'+(id===i?'<span class="lime">'+icon('CircleCheck')+'</span>':next),'listItem '+(i===id?'on':''))).join('')+'<p id="empty" '+(list.length?'hidden':'')+'>No courses match this filter.</p></div></div>'+
 '<section class="box cover">'+art(id)+'<div class="wash"></div><div class="content">'+locationTag()+'<h2>'+courses[id][0]+'</h2>'+bits()+'<div class="row">'+btn('setup','Set up round'+arrow,'btn primary')+btn('favorite',icon('Heart'),'btn square '+(favorites.includes(id)?'liked':''),'Toggle favorite')+btn('manage',icon('Ellipsis'),'btn square','Course options')+'</div></div></section></div></div>'
}
const dates=['Dec 24','Dec 21','Dec 18','Dec 14','Dec 11','Dec 9','Dec 6','Dec 4','Nov 30','Nov 28']
const scores=[78,81,79,83,80,84,82,86,83,85]
const roundIds=[0,3,1,2,4,1,2,3,4,0]
const metric=(t,n,s='')=>'<div class="metric"><small>'+t+'</small><strong>'+n+'<span class="up">'+s+'</span></strong></div>'
function chart(){
 const pts=scores.slice().reverse().map((s,i)=>[24+i*61,16+(s-76)*11])
 return '<svg class="chart" width="600" height="175" viewBox="0 0 600 175"><defs><linearGradient id="fill" x2="0%" y2="100%"><stop stop-color="#d2fa72" stop-opacity=".24"/><stop offset="1" stop-color="#d2fa72" stop-opacity="0"/></linearGradient></defs>'+
 [16,71,126].map(y=>'<path d="M24 '+y+'h549" stroke="#daeadd29" stroke-dasharray="5 6"/>').join('')+
 '<path d="M'+pts.join(' L')+'V140H24Z" fill="url(#fill)"/><path d="M'+pts.join(' L')+'" stroke="#d2fa72" stroke-width="3" fill="none"/>'+
 pts.map(([x,y],i)=>'<circle cx="'+x+'" cy="'+y+'" r="5" fill="#d2fa72"/><text x="'+x+'" y="'+(y-14)+'" text-anchor="middle" fill="#e0e9e4" font-family="Segoe UI" font-size="16">'+scores[9-i]+'</text>').join('')+
 '<g font-family="Segoe UI" font-size="16" fill="#adbbb5"><text x="2" y="165">Nov 28</text><text x="271" y="165">Dec 10</text><text x="540" y="165">Dec 24</text></g></svg>'
}
const roundRow=i=>{let c=roundIds[i];return btn('score:'+i,'<span class="row"><span class="thumb">'+art(c)+'</span>'+courses[c][0]+'</span><span class="dim">'+dates[i]+', 2026</span><span>Stroke play</span><span>18</span><span class="score">'+scores[i]+'<span class="up">+'+(scores[i]-courses[c][3])+'</span></span>'+next,'statsRow')}
function historyPage(){
 return '<div class="page">'+heading('History','<div class="row">'+btn('players',avatar(profile)+people[profile]+down,'textlink')+rule+btn('log',icon('CalendarDays',20)+'Last 10 rounds'+down,'btn sm')+'</div>')+
 '<div class="box graph"><div class="values">'+metric('Scoring average','82.1')+metric('Best round','78', ' +6')+metric('Fairways hit','64%')+metric('Greens in regulation','48%')+'</div><figure><div class="spread"><h4>Score trend</h4><span class="lime line">'+icon('TrendingDown',21)+'7 strokes lower</span></div>'+chart()+'</figure></div>'+
 '<div class="spread statsTitle"><h3>Recent rounds</h3>'+btn('log','View all'+arrow,'textlink')+'</div><div class="statsRow label"><span>Course</span><span>Date</span><span>Format</span><span>Holes</span><span>Score</span></div>'+[0,1,2].map(roundRow).join('')+'</div>'
}
const categories=[['Monitor','Display'],['Volume2','Sound'],['Flag','Playing'],['Video','Camera'],['PanelsTopLeft','Screen layout'],['FolderOpen','Updates and files'],['Radio','Launch monitor'],['Keyboard','Key bindings'],['Mic','Caddie'],['AudioLines','Commentary']]
const details=[[],['Master volume','Course ambience','Speakers'],['Distance units','Green speed','Ball tracer'],['Follow shots','Camera height','Replay'],['Shot data','Minimap','Wind indicator'],['Automatic updates','Courses folder'],['Device','Connection','Handedness'],['Menu','Scorecard','Course designer'],['Advice','Voice'],['Commentary','Voice volume']]
const defaults=[[],['80%','70%','Default'],['Yards','10 ft','On'],['On','Normal','On'],['Right','Left','On'],['On','Courses'],['FlightScope Mevo+','Connected','Right'],['Esc','Tab','R'],['On','Default'],['On','75%']]
function row(k,v){return '<div class="spread setRow"><span>'+k+'</span>'+v+'</div>'}
function selector(k){return row(k,k==='Vertical sync'?btn('toggle','<i></i>','btn switch '+(val(k)==='On'?'on':''),'Vertical sync '+val(k)):btn('pick:'+k,val(k)+down,'btn sm'))}
function settingsPage(){
 const side=categories.map(([i,t],n)=>(n===6?'<div class="divider"></div>':'')+btn('cat:'+n,icon(i,22)+t,n===category?'on':'')).join('')
 const section=category?'<h3>'+categories[category][1]+'</h3>'+details[category].map((n,i)=>row(n,'<span class="dim">'+defaults[category][i]+'</span>')).join(''):'<h3>Screen</h3>'+['Display mode','Monitor','Resolution','Vertical sync'].map(selector).join('')+'<h3 style="margin-top:26px">Quality and speed</h3>'+['Graphics quality','Render resolution','Picture brightness'].map(selector).join('')
 return '<div class="page">'+heading('Settings',btn('reset',icon('RotateCcw',19)+'Restore defaults','btn sm'))+'<div class="sidelayout"><div class="side">'+side+'</div><div class="setGrid"><div>'+section+'</div><div><section class="box"><div class="previewPic">'+art(1)+'</div><div class="hint"><h4 class="line">'+icon(category?categories[category][0]:'Sparkles',23)+(category?categories[category][1]:'Graphics quality')+'</h4><p>'+(category?'Example preferences for this simulator. Open Display to try changing the screen and quality options.':'Higher quality adds detail to trees, shadows, and turf. Lower the render resolution for smoother play on a projector.')+'</p>'+btn(category?'cat:0':'recommend',category?'Display settings':icon('Gauge')+'Pick for this PC','btn sm')+'</div></section></div></div></div></div>'
}
function players(){
 const distances=[['Driver',257],['3 wood',228],['5 iron',187],['6 iron',175],['7 iron',163],['8 iron',150],['9 iron',137],['Pitching wedge',122],['Sand wedge',94]]
 return '<div class="page">'+heading('Players',segment('profile',people,profile))+'<div class="split"><section class="profileCard box">'+contour+avatar(profile)+'<h2>'+people[profile]+'</h2><p>Player profile</p>'+row('Plays',profile===1?'Left-handed':'Right-handed')+row('Handicap index',['9.4','14.2','11.8'][profile])+row('Preferred tees','Blue')+btn('roster',icon('Users')+'Choose round players','btn sm')+'</section><section><div class="spread"><h3>My clubs</h3><span class="dim">Carry distance · yards</span></div><div style="margin:15px 0 21px">'+distances.map(([name,d])=>{d-=profile*8;return '<div class="club"><span>'+name+'</span><div><i style="width:'+d/2.6+'%"></i></div><b>'+d+' yd</b></div>'}).join('')+'</div><div class="spread bottom">'+btn('history',icon('History')+'Round history','back')+btn('setup','Round setup'+arrow,'btn primary')+'</div></section></div></div>'
}
function builder(){
 return '<div class="page">'+heading('Course builder',btn('import',icon('FolderOpen')+'Load shared','btn sm'))+'<div class="split builder"><section class="map box"><label class="row search">'+icon('Search')+'<input aria-label="Find course" value="Pebble Beach, California"></label><div class="zoom">'+btn('in',icon('Plus'),'btn square','Zoom in')+btn('out',icon('Minus'),'btn square','Zoom out')+'</div><small>© OpenStreetMap contributors · ODbL</small></section><section class="buildDetails box"><div class="previewPic">'+art(0)+'</div><div class="hint"><div class="eyebrow">Selected course</div><h2>Pebble Beach</h2><p>Monterey County, California</p>'+row('Course layout','18 holes · Par 72')+row('Map data','OpenStreetMap')+row('Elevation','USGS 3DEP')+btn('build','Build course'+arrow,'btn primary')+'</div></section></div></div>'
}
const menuItem=(a,i,t)=>btn(a,icon(i,23)+t+'<span class="push">'+next+'</span>','listItem')
function pause(){
 return art(practice?-1:id)+'<div class="full pauseWash"></div><div class="pauseMenu"><div class="eyebrow">'+icon('Pause',20)+(practice?'Practice paused':'Round paused')+'</div><h1>'+(practice?'Driving range':courses[id][0])+'</h1><p>'+(practice?'Free practice':val('Game format')+' &nbsp; · &nbsp; '+val('Tees')+' tees')+'</p>'+btn('resume','Resume '+(practice?'practice':'round')+icon('Play'),'btn primary')+menuItem('card','Table2','Scorecard')+menuItem('pick:Weather','CloudSun','Weather')+menuItem('cat:3','Video','Camera')+menuItem('cat:0','Settings','Settings')+menuItem('play','LogOut','Exit to menu')+'</div><div class="row box pauseStats">'+avatar(profile)+metric('Player',people[profile].split(' ')[0])+rule+(practice?metric('Shots','12')+rule+metric('Club','7 iron'):metric('Hole','07 / 18')+rule+metric('Par','3')+rule+metric('To pin','106 yd'))+'</div>'
}
let parentDialog='',selectedGame=0,zoom=1,trail=[]
const pickRow=(a,t,on=false)=>btn(a,t+(on?'<span class="push lime">'+icon('Check')+'</span>':''),'listItem '+(on?'on':''))
function modal(){
 const [action,arg]=overlay.split(':')
 let title='',body=''
 const done=btn('close','Done','btn primary')
 const note=t=>'<p>'+t+'</p>'
 const stats=(k,v)=>row(k,'<span class="dim">'+v+'</span>')
 switch(action){
 case 'more':
   title='More'
   body=[['players','Users','Players and clubs'],['settings','Settings','Settings'],['addons','Box','Add-ons and mods'],['help','CircleHelp','Help'],['pause','Pause','Preview pause menu'],['quit','Power','Quit game']].map(x=>menuItem(...x)).join('')
   break
 case 'help':
   title='Menu preview'
   body=note('Use the top menu to switch screens. On Play, use the arrow keys to browse courses. Press Esc to go back.')+'<div class="overlay-note">'+note('Press 1–9 to jump to a mockup. This offline demo uses sample data and leaves your game files unchanged.')+'</div>'+done
   break
 case 'addons':
   title='Add-ons and mods'
   body=stats('Range games','Enabled')+stats('Shot tracer','Enabled')+stats('Course builder','Enabled')+stats('Local mods','None installed')+done
   break
 case 'monitor':
   title='Launch monitor'
   body=stats('Device','FlightScope Mevo+')+stats('Status','<span class="lime">Connected</span>')+stats('Player',people[profile])+btn('cat:6','Monitor settings'+arrow,'btn primary')
   break
 case 'pick':
   title=arg
   body='<div class="'+(settings[arg].length>8?'gridOpts':'')+'">'+settings[arg].slice(1).map((s,i)=>pickRow('choose:'+i,s,s===val(arg))).join('')+'</div>'
   break
 case 'advanced':
   title='Round options'
   body=choice('Handicaps')+choice('Starting hole')+done
   break
 case 'roster':
   title='Round players'
   body=people.map((s,i)=>pickRow('person:'+i,avatar(i)+s,active.includes(i))).join('')+done
   break
 case 'games':
   title='Range games'
   body=games.map(([i,n],j)=>menuItem('game:'+j,i,n)).join('')
   break
 case 'game':
   title=games[selectedGame][1]
   body=(selectedGame<2?choice('Target distance'):'')+choice('Shots')+btn('range','Start game'+arrow,'btn primary')
   break
 case 'onCourse':
   title='Practice on a course'
   body=courses.map(([n],i)=>pickRow('practiceCourse:'+i,n,i===id)).join('')+btn('practiceStart','Start practice'+arrow,'btn primary')
   break
 case 'saved':
   title='Saved shots'
   body=stats('7 iron · Pebble Beach','163 yd')+stats('Driver · Banff Springs','261 yd')+stats('5 iron · Old Course','184 yd')+done
   break
 case 'log':
   title='Round history'
   body=dates.map((d,i)=>btn('score:'+i,'<span class="dim">'+d+'</span>'+courses[roundIds[i]][0]+'<span class="push">'+scores[i]+'</span>'+next,'listItem')).join('')
   break
 case 'score': {
   const i=Number(arg), c=roundIds[i]
   title='Round details'
   body='<div class="previewPic">'+art(c)+'</div><h3>'+courses[c][0]+'</h3>'+note(dates[i]+', 2026 · Stroke play')+stats('Front 9',Math.floor(scores[i]/2))+stats('Back 9',Math.ceil(scores[i]/2))+stats('Total',scores[i]+' (+'+(scores[i]-courses[c][3])+')')+done
   break }
 case 'card':
   title='Scorecard'
   body='<h3>'+courses[id][0]+'</h3>'+stats('Player',people[active[0]])+stats('Holes completed','6')+stats('Strokes','26')+stats('To par','+2')+done
   break
 case 'manage':
   title=courses[id][0]
   body=menuItem('builder','Pencil','Course builder')+menuItem('favorite','Heart',favorites.includes(id)?'Remove from favorites':'Add to favorites')+menuItem('share','Share2','Share course')
   break
 case 'recommend':
   title='Recommended settings'
   body=note('Sample preset for a 1080p projector.')+stats('Graphics quality','High')+stats('Render resolution','75%')+btn('preset','Preview preset','btn primary')
   break
 case 'build':
   title='Build course'
   body=stats('Course','Pebble Beach')+stats('Holes','18')+note('This preview stops before downloading or saving course data.')+btn('openCourse','View course'+arrow,'btn primary')
   break
 case 'host':
   title='Online lobby'
   body=note(courses[id][0]+' · '+val('Holes'))+stats('Host',people[active[0]])+stats('Room code','BSG-4826')+btn('quick','Start round'+arrow,'btn primary')
   break
 default:
   title=({share:'Share course',import:'Load shared course',resume:'Resume play',quit:'Quit game'})[action]||'Menu preview'
   body=note('This is a menu mockup. No game session or file changes will be made.')+btn('play','Back to play'+arrow,'btn primary')
 }
 return '<div class="shade"><section class="box dialog" role="dialog" aria-modal="true" aria-label="'+title+'"><div class="spread"><h2>'+title+'</h2>'+btn('close',icon('X',26),'','Close')+'</div>'+body+'</section></div>'
}
function go(s){
 if(s==='play')trail=[]
 else if(screen!==s&&trail.at(-1)===s)trail.pop()
 else if(screen!==s)trail.push(screen)
 overlay=parentDialog=''
 if(s==='pause'&&screen!=='practice'&&screen!=='settings')practice=false
 screen=s
 history.replaceState(null,'','#'+s)
 render()
}
function act(a){
 let [k,x]=a.split(':'),n=Number(x)
 if(pages.includes(a)){if(a==='settings')category=0;go(a);return}
 switch(k){
 case 'close':overlay=parentDialog;parentDialog='';break
 case 'course':case 'select':case 'practiceCourse':id=n;break
 case 'layout':layout=!layout;break
 case 'online':online=!!n;break
 case 'filter':filter=n;break
 case 'profile':profile=n;active=[n,...active.filter(p=>p!==n)];break
 case 'person':
   if(!active.includes(n))active.push(n)
   else if(active.length>1)active=active.filter(i=>i!==n)
   break
 case 'favorite':
   favorites=favorites.includes(id)?favorites.filter(i=>i!==id):[...favorites,id]
   overlay='';break
 case 'pick':parentDialog=overlay;overlay=a;break
 case 'choose':{
   const field=overlay.slice(5)
   values[field]=settings[field][n+1]
   if(field==='Holes')values['Starting hole']=n===2?'Hole 10':'Hole 1'
   overlay=parentDialog;parentDialog='';break}
 case 'toggle':values['Vertical sync']=val('Vertical sync')==='On'?'Off':'On';break
 case 'reset':Object.keys(settings).slice(8,16).forEach(k=>delete values[k]);break
 case 'preset':values['Graphics quality']='High';values['Render resolution']='75%';overlay='';break
 case 'cat':category=n;go('settings');return
 case 'game':selectedGame=n;overlay=a;break
 case 'start':if(online){overlay='host';break}
 case 'quick':case 'practiceStart':practice=false;go('pause');return
 case 'range':practice=true;go('pause');return
 case 'openCourse':id=0;go('play');return
 case 'in':case 'out':
   zoom=Math.max(1,Math.min(2.5,zoom+(k==='in' ? .25 : -.25)))
   document.querySelector('.map').style.backgroundSize=(zoom===1?'contain':(zoom*79)+'%')+',25px 25px,25px 25px,auto'
   return
 default:overlay=a;parentDialog=''
 }
 render()
}
stage.addEventListener('click',e=>{
 const b=e.target.closest('[data-action]')
 if(b)act(b.dataset.action)
 else if(e.target.classList.contains('shade'))act('close')
})
stage.addEventListener('input',e=>{
 if(e.target.id!=='find')return
 const q=e.target.value.trim().toLowerCase()
 let count=0
 for(const b of stage.querySelectorAll('.courses button')){
   const match=courses[b.dataset.action.split(':')[1]].join(' ').toLowerCase().includes(q)
   b.style.display=match?'flex':'none'
   if(match)count++
 }
 document.querySelector('#empty').hidden=!!count
})
document.addEventListener('keydown',e=>{
 if(e.key==='Escape'){if(overlay)act('close');else go(trail.at(-1)||'play');return}
 if(e.target.tagName==='INPUT'||e.ctrlKey||e.altKey||e.metaKey||overlay)return
 if(/^[1-9]$/.test(e.key))go(pages[Number(e.key)-1])
 if(screen==='play'&&['ArrowRight','ArrowLeft'].includes(e.key))act('course:'+((id+(e.key==='ArrowRight'?1:4))%5))
})
window.onhashchange=()=>{if(pages.includes(location.hash.slice(1)))go(location.hash.slice(1))}


render()


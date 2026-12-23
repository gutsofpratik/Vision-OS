import QtQuick
import QtTest
import GlassShell
// Batch110: regression test for batch106 Search expanded-panel
// spring/fade. Test-sampling fix only -- product fade
// unchanged (Theme.panelInMs 110 / panelOutMs 70, OutQuint).
//
// Why not just sample intermediates: OutQuint is past 0.95
// by ~45% of the duration, and under xvfb/pile frame
// starvation a single frame can span the whole fade.
// Measured on the 106-109 pile: signal sampling delivered
// 0.966,0.974,1; 5ms polling after keyClick and a 2ms Timer
// started before it both still saw only 1.000, because
// keyClick's event processing blocks past the 110ms fade.
// Settled state was correct every time.
//
// So assert what batch106 actually guarantees -- the panel
// does not pop in one frame -- two ways, either suffices:
//   (a) an intermediate opacity in (0.05,0.95) is sampled
//       (signal + poll + timer union), or
//   (b) wall time from the expanded flip to opacity
//       settling is at least half the nominal fade
//       (>=55ms in, >=35ms out). Frame starvation can only
//       delay the settle sample, never advance it, so (b)
//       cannot pass for an instant pop.
// Settled-state compares are unchanged and strict.
//
// Requires batch106 (expandedBg opacity Behavior); without
// it bg.opacity never leaves 1 and the rest compare fails,
// which is the correct red. Assumes reduceMotion off
// (harness default); with it the fade is 0ms by design.
TestCase {
 name:"Search106"; when:windowShown
 Component { id: comp; SearchOverlay {} }
 function collect(item,out){ if(!item||out.indexOf(item)>=0) return; out.push(item);
  var ch=item.children||[]; for(var i=0;i<ch.length;i++) collect(ch[i],out);
  var d=item.data||[]; for(var j=0;j<d.length;j++) if(d[j]!==item) collect(d[j],out) }
 function findAll(win,pred){ var all=[]; collect(win.contentItem,all); return all.filter(pred) }
 property var sampleBg: null
 property var sampleCard: null
 property var sampleH: []
 property var sampleO: []
 Timer { id: sampler; interval: 2; repeat: true
  onTriggered: { if (sampleBg) { sampleO.push(sampleBg.opacity)
                                 sampleH.push(sampleCard.height) } } }
 function poll(card,bg,seenH,seenO,ms){
  for(var t=0;t<ms;t+=5){ wait(5); seenH.push(card.height); seenO.push(bg.opacity) } }
 function test_expand_collapse_type(){
  var win=createTemporaryObject(comp,this); verify(win)
  ShellPrefs.setString("search/intro-seen","1")
  win.entered=true; ShellState.showPanel("search")
  waitForRendering(win.contentItem); wait(900)
  var bg=findAll(win,function(o){return o.radius===22&&o.width>480&&o.height!==undefined})[0]
  var card=findAll(win,function(o){return o.radius===20&&o.width>480&&o.color!==undefined&&o.clip===true})[0]
  console.log("bg="+(bg?bg.width+"x"+bg.height+" op="+bg.opacity+" vis="+bg.visible:"null")+" card="+(card?card.width+"x"+card.height+" vis="+card.visible+" en="+card.enabled:"null")+" expanded="+win.expanded)
  verify(bg); verify(card)
  compare(win.expanded,false); verify(card.height<=1); verify(!card.visible); compare(bg.opacity,0)
  var field=findAll(win,function(o){return o.placeholder==="Spotlight Search"})[0]; verify(field)
  field.forceActiveFocus(); wait(200)
  var seenH=[],seenO=[]
  var flipT=0, settleT=0
  win.expandedChanged.connect(function(){ flipT=Date.now(); settleT=0 })
  card.heightChanged.connect(function(){seenH.push(card.height)})
  bg.opacityChanged.connect(function(){ seenO.push(bg.opacity)
   if ((win.expanded&&bg.opacity>=1)||(!win.expanded&&bg.opacity<=0))
    if (!settleT) settleT=Date.now() })
  sampleBg=bg; sampleCard=card; sampleH=seenH; sampleO=seenO
  sampler.start(); keyClick(Qt.Key_A); poll(card,bg,seenH,seenO,800); sampler.stop(); wait(400)
  var fadeInMs=settleT&&flipT?settleT-flipT:-1
  var midIn=seenO.some(function(v){return v>0.05&&v<0.95})
  console.log("after type text="+field.text+" expanded="+win.expanded+" cardH="+card.height+" cardVis="+card.visible+" cardEn="+card.enabled+" bgOp="+bg.opacity+" bgH="+bg.height+" fadeInMs="+fadeInMs+" midIn="+midIn+" seenH="+seenH.map(function(v){return Math.round(v)}).join(",")+" seenO="+seenO.map(function(v){return v.toFixed(3)}).join(","))
  compare(win.expanded,true); verify(card.height>=62); verify(card.visible); compare(card.enabled,true); compare(bg.opacity,1)
  verify(seenH.some(function(v){return v>2&&v<card.height-2}))
  verify(midIn||fadeInMs>=55)
  seenH=[]; seenO=[]; sampleH=seenH; sampleO=seenO
  sampler.start(); keyClick(Qt.Key_Backspace); poll(card,bg,seenH,seenO,800); sampler.stop(); wait(700)
  var fadeOutMs=settleT&&flipT?settleT-flipT:-1
  var midOut=seenO.some(function(v){return v>0.05&&v<0.95})
  console.log("after clear text='"+field.text+"' expanded="+win.expanded+" cardH="+card.height+" cardVis="+card.visible+" cardEn="+card.enabled+" bgOp="+bg.opacity+" bgVis="+bg.visible+" fadeOutMs="+fadeOutMs+" midOut="+midOut+" seenH="+seenH.map(function(v){return Math.round(v)}).join(",")+" seenO="+seenO.map(function(v){return v.toFixed(3)}).join(","))
  compare(win.expanded,false); verify(card.height<=1); verify(!card.visible); compare(card.enabled,false)
  compare(bg.opacity,0); verify(!bg.visible)
  verify(seenH.some(function(v){return v>2}))
  verify(midOut||fadeOutMs>=35)
  ShellState.searchOpen=false
 }
}

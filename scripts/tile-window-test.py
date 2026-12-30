#!/usr/bin/env python3
"""Window tiling tests (Dec 23): drive the real KWin tile
manager JS under node with compositor stubs and assert
prototype geometry / restore / pair / drag preview, plus
structural checks on the Columns3 button, green hold menu,
Window menu and packaging. 50+ assertions."""
import pathlib, re, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
fails = []
count = 0
def expect(cond, name):
    global count; count += 1
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

HARNESS = r"""
const fs = require('fs');
let shortcuts = {}, dbus = [];
function sig() { const fns=[]; return { connect:f=>fns.push(f),
  fire:(...a)=>fns.forEach(f=>f(...a)) }; }
function win(id, x,y,w,h) { return { internalId:id,
  frameGeometry:{x,y,width:w,height:h}, specialWindow:false,
  desktopWindow:false, minimized:false, moveable:true,
  resizeable:true, fullScreen:false, maximizeMode:0,
  output:{geometry:{x:0,y:0,width:1280,height:800}},
  desktops:[1], onAllDesktops:false,
  interactiveMoveResizeStarted:sig(), moveResizedChanged:sig(),
  interactiveMoveResizeFinished:sig(),
  setMaximize(a,b){ this.maximizeMode = a&&b?3:0; } }; }
let A = win('a',200,150,800,500), B = win('b',300,200,700,450);
global.KWin = { MaximizeArea:1, FullScreenArea:2 };
global.workspace = { activeWindow:A, windows:[A,B],
  cursorPos:{x:640,y:400},
  windowActivated:sig(), windowAdded:sig(), windowRemoved:sig(),
  clientArea:(kind,w)=> kind===1
    ? {x:0,y:28,width:1280,height:800-28-64}
    : {x:0,y:0,width:1280,height:800} };
global.registerShortcut = (name,text,def,fn)=>{ shortcuts[name]={text,def,fn}; };
global.callDBus = (...a)=>{ dbus.push(a); };
eval(fs.readFileSync(process.argv[2],'utf8'));
let n=0, bad=0;
function eq(got,want,name){ n++;
  const ok = JSON.stringify(got)===JSON.stringify(want);
  console.log((ok?'PASS ':'FAIL ')+name+' got='+JSON.stringify(got));
  if(!ok) bad++; }
function geo(w){ const g=w.frameGeometry;
  return [g.x,g.y,g.width,g.height]; }
// work area y28 h708; inset8: left8 top36 W1264 H692
const want = { left:[8,36,628,692], right:[644,36,628,692],
  'third-l':[8,36,416,692], 'third-c':[432,36,415,692],
  'third-r':[856,36,416,692], tl:[8,36,628,342],
  tr:[644,36,628,342], bl:[8,386,628,342], br:[644,386,628,342],
  fill:[8,36,1264,692], center:[240,132,800,500] };
for (const z of Object.keys(want)) {
  shortcuts['glass-tile-'+z].fn();
  eq(geo(A), want[z], 'tile '+z+' geometry');
  const st = dbus.filter(d=>d[3]==='SetTileState').pop();
  eq([st[4],st[5]], [z,true], 'tile '+z+' state report');
}
// re-tile keeps ORIGINAL prev; restore returns exact rect
shortcuts['glass-tile-restore'].fn();
eq(geo(A), [200,150,800,500], 'restore exact pre-tile rect');
let st = dbus.filter(d=>d[3]==='SetTileState').pop();
eq([st[4],st[5]], ['',false], 'restore clears state');
// shortcuts chords
eq(shortcuts['glass-tile-left'].def,'Ctrl+Alt+Left','left chord');
eq(shortcuts['glass-tile-right'].def,'Ctrl+Alt+Right','right chord');
eq(shortcuts['glass-tile-fill'].def,'Ctrl+Alt+Up','fill chord');
eq(Object.keys(shortcuts).length,14,'14 tile actions registered');
// pair: A left, B right, A stays active
workspace.windowActivated.fire(B);
workspace.activeWindow=A; workspace.windowActivated.fire(A);
shortcuts['glass-tile-pair'].fn();
eq(geo(A), want.left, 'pair active left');
eq(geo(B), want.right, 'pair previous right');
eq(workspace.activeWindow===A, true, 'pair keeps focus');
// drag preview + commit: drag B to left edge
workspace.activeWindow=B;
B.interactiveMoveResizeStarted.fire();
workspace.cursorPos={x:4,y:600};
B.frameGeometry={x:0,y:300,width:628,height:692};
B.moveResizedChanged.fire(); // drag-out untile step
B.moveResizedChanged.fire(); // edge preview step
let pv = dbus.filter(d=>d[3]==='SetTilePreview').pop();
eq([pv[4],pv[5],pv[6],pv[7],pv[8],pv[9]],
   ['left','Left half',8,36,628,692],'drag preview rect+label');
B.interactiveMoveResizeFinished.fire();
eq(geo(B), want.left, 'drag release commits tile');
pv = dbus.filter(d=>d[3]==='SetTilePreview').pop();
eq(pv[4],'','preview cleared on release');
// drag-out restores pre-tile size (B prev was 700x450)
B.interactiveMoveResizeStarted.fire();
workspace.cursorPos={x:400,y:100};
B.frameGeometry={x:100,y:80,width:628,height:692};
B.moveResizedChanged.fire();
eq([B.frameGeometry.width,B.frameGeometry.height],[700,450],
   'drag-out restores pre-tile size');
B.interactiveMoveResizeFinished.fire();
// corner zone preview
workspace.activeWindow=A;
A.interactiveMoveResizeStarted.fire();
workspace.cursorPos={x:1275,y:790};
A.frameGeometry={x:600,y:400,width:628,height:692};
A.moveResizedChanged.fire(); A.moveResizedChanged.fire();
pv = dbus.filter(d=>d[3]==='SetTilePreview').pop();
eq(pv[4],'br','corner drag zone bottom-right quarter');
A.interactiveMoveResizeFinished.fire();
eq(geo(A), want.br, 'corner drag commits quarter');
// Fullscreen windows are protected. Normal maximized windows can tile.
A.fullScreen=true; A.maximizeMode=3;
shortcuts['glass-tile-left'].fn();
eq([A.fullScreen,A.maximizeMode,geo(A)],[true,3,want.br], 'protect fullscreen');
A.fullScreen=false;
shortcuts['glass-tile-left'].fn();
eq([A.maximizeMode,geo(A)],[0,want.left], 'tile exits maximize');
// special window untouched
let S=win('s',0,0,100,100); S.specialWindow=true;
workspace.activeWindow=S; shortcuts['glass-tile-left'].fn();
eq(geo(S),[0,0,100,100],'special window not tiled');
console.log('JS-ASSERTIONS '+n+' FAILURES '+bad);
process.exit(bad?1:0);
"""
with tempfile.NamedTemporaryFile('w', suffix='.js', delete=False) as f:
    f.write(HARNESS); harness = f.name
r = subprocess.run(['node', harness,
    str(ROOT/'shell/data/kwin/glass-tile-manager/contents/code/main.js')],
    capture_output=True, text=True)
print(r.stdout, end=''); print(r.stderr, end='')
expect(r.returncode == 0, 'tile manager JS harness')
m = re.search(r'JS-ASSERTIONS (\d+)', r.stdout)
count += int(m.group(1)) if m else 0

def read(p): return (ROOT/p).read_text()
icon = read('apps/glass-ui/qml/TileColumnsIcon.qml')
for frag in ['M9 3v18','M15 3v18','lineWidth = 2','arcTo(21, 3']:
    expect(frag in icon, f'Columns3 exact path {frag}')
gw = read('apps/glass-ui/qml/GlassWindow.qml')
for frag in ['TileColumnsIcon','qsTr("Tile window")','openTileMenu',
             'Pair with previous app','Restore previous size',
             'Return to Previous Position','Left half','Right half',
             'Centre third','Top-left quarter','_withTileMenus',
             'anchors.rightMargin: 10']:
    expect(frag in gw, f'GlassWindow {frag}')
tl = read('apps/glass-ui/qml/TrafficLights.qml')
for frag in ['pressAndHoldInterval: 450','Qt.RightButton',
             'id: "tile-fill"', 'w.tileWindow(id.substring(5))','_tileSubmenuItems']:
    expect(frag in tl, f'TrafficLights {frag}')
fa = read('shell/src/focusedapp.cpp')
for frag in ['tileSubmenuItems','SetTileState','SetTilePreview',
             'InvokeTileAction','runTileAction','glass-',
             'Pair with previous app','Return to Previous Position']:
    expect(frag in fa, f'FocusedApp {frag}')
kwinrc = read('profile/airootfs/etc/xdg/kwinrc')
expect('glass-tile-managerEnabled=true' in kwinrc, 'kwinrc manager on')
expect('ElectricBorderTiling=false' in kwinrc, 'kwinrc no double-tile')
pkg = read('packaging/glass-shell/PKGBUILD')
expect('glass-tile-manager/contents/code/main.js' in pkg, 'pkg manager')
for z in ['left','right','third-l','third-c','third-r','tl','tr',
          'bl','br','fill','center','pair','restore']:
    expect((ROOT/f'shell/data/kwin/glass-window-action/tile-{z}.js').exists(),
           f'fallback tile-{z}.js')
    expect(f'tile-{z}' in pkg, f'pkg installs tile-{z}')
# gap fixes (finisher lane): dbusmenu Window-menu injection,
# resize-drag guard, in-window checkmark/Restore state,
# menu model refresh on open, preview output offset
expect('tileSubmenuItems(windowReal, m_tileZone, m_tileHasPrev)' in fa
       and 'patchTileState(out, m_tileZone, m_tileHasPrev)' in fa,
       'dbusmenu Window menu gets Tile injection')
mgr = read('shell/data/kwin/glass-tile-manager/contents/code/main.js')
expect('w.resize === true' in mgr, 'resize drag is not a tile drag')
for frag in ['property string _tileZone', '_tileMenuModel()',
             'menu.model = win._tileMenuModel()',
             'enabled: win._tileZone !== ""']:
    expect(frag in gw, f'GlassWindow state {frag}')
expect('_zoomMenuModel()' in tl
       and 'menu.model = root._zoomMenuModel()' in tl,
       'green menu model refreshes on open')
# foreign-window Columns3 button (native decoration) + shell
# overlay Tile menu + Store Update/Install buttons (Dec 23)
deco = read('shell/decoration/visionglassdecoration.cpp')
for frag in ['Type::Custom', 'glass-tile-menu', 'm_tileButton',
             'pt(9, 3)', 'pt(15, 3)']:
    expect(frag in deco, f'decoration tile button {frag}')
expect('OpenTileMenuAt' in fa, 'shell OpenTileMenuAt')
tm = read('shell/qml/TileMenu.qml')
for frag in ['tileMenuOpen', 'Pair with previous app',
             'Return to Previous Position', 'invokeAction']:
    expect(frag in tm, f'TileMenu {frag}')
expect('glass-tile-menu' in mgr and 'OpenTileMenuAt' in mgr,
       'manager anchor report')
store = read('apps/glass-store/qml/Main.qml')
for frag in ['function updateFor', 'function doUpdate',
             'qsTr("Install")', 'qsTr("Update")']:
    expect(frag in store, f'Store {frag}')
wp = read('shell/qml/Wallpaper.qml')
expect('tilePreviewX - win.x' in wp, 'preview offset by output origin')
expect('tilePreviewZone' in wp and 'radius: 18' in wp,
       'wallpaper accent preview + pill')
print(f'TOTAL {count} assertions, {len(fails)} failures')
sys.exit(1 if fails else 0)

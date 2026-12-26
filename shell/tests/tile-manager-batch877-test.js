// batch877: glass-tile-manager behaviour harness (Testing batch874
// F1-F10). Loads the real KWin script with a mocked workspace --
// harness, NOT VM. Run: node shell/tests/tile-manager-batch877-test.js
"use strict";
const fs = require("fs"), path = require("path"), vm = require("vm");
const ROOT = path.join(__dirname, "..", "..");
const SRC = fs.readFileSync(path.join(ROOT,
  "shell/data/kwin/glass-tile-manager/contents/code/main.js"), "utf8");
let pass = 0, fail = 0;
function check(name, cond) {
  if (cond) { pass++; console.log("PASS " + name); }
  else { fail++; console.log("FAIL " + name); }
}
function sig() { const f = []; return { connect: fn => f.push(fn),
  fire: (...a) => f.slice().forEach(fn => fn(...a)) }; }
let uid = 0;
function win(geo, extra) {
  const w = Object.assign({
    internalId: "w" + (++uid), frameGeometry: Object.assign({}, geo),
    specialWindow: false, desktopWindow: false, minimized: false,
    moveable: true, resizeable: true, fullScreen: false,
    maximizeMode: 0, onAllDesktops: false, desktops: ["d1"],
    output: { geometry: { x: 0, y: 0, width: 1920, height: 1080 } },
    move: false, resize: false,
    interactiveMoveResizeStarted: sig(), moveResizedChanged: sig(),
    interactiveMoveResizeFinished: sig(), frameGeometryChanged: sig(),
    geometryChanged: sig(), outputChanged: sig(),
    desktopsChanged: sig(), minimizedChanged: sig(),
    fullScreenChanged: sig(),
    setMaximize() { this.maximizeMode = 0; }
  }, extra || {});
  return w;
}
function env(opts) {
  opts = opts || {};
  const e = { dbus: [], shortcuts: {}, config: opts.config || {},
    area: opts.area || { x: 0, y: 36, width: 1920, height: 948 } };
  e.ws = { activeWindow: null, windows: opts.windows || [],
    cursorPos: { x: 0, y: 0 }, screens: opts.screens || [],
    windowActivated: sig(), windowAdded: sig(), windowRemoved: sig(),
    clientArea: () => Object.assign({}, e.area) };
  const sandbox = { workspace: e.ws, KWin: { MaximizeArea: 1,
      FullScreenArea: 2 }, console,
    registerShortcut: (id, label, chord, fn) =>
      { e.shortcuts[id] = { label, chord, fn }; },
    callDBus: (...a) => e.dbus.push(a),
    readConfig: (k, d) => (k in e.config ? e.config[k] : d) };
  vm.createContext(sandbox);
  vm.runInContext(SRC, sandbox);
  e.activate = w => { e.ws.activeWindow = w;
    e.ws.windowActivated.fire(w); };
  e.lastState = () => { const s = e.dbus.filter(a =>
    a[3] === "SetTileState"); return s.length ? s[s.length - 1] : null; };
  e.lastPreview = () => { const s = e.dbus.filter(a =>
    a[3] === "SetTilePreview"); return s.length ? s[s.length - 1] : null; };
  e.drag = (w, to, opts2) => { opts2 = opts2 || {};
    w.move = true; w.resize = false;
    w.interactiveMoveResizeStarted.fire();
    e.ws.cursorPos = { x: to.x, y: to.y };
    if (!opts2.keepGeo) w.frameGeometry = Object.assign({},
      w.frameGeometry, { x: to.x - 100, y: to.y - 20 });
    w.moveResizedChanged.fire();
    if (opts2.restoreGeo) w.frameGeometry = opts2.restoreGeo;
    if (!opts2.noFinish) w.interactiveMoveResizeFinished.fire();
    w.move = false; };
  return e;
}
const G = { x: 400, y: 200, width: 800, height: 600 };

// F1: Hold Option on + Option not held => drag never previews/tiles.
{
  const w = win(G); const e = env({ windows: [w],
    config: { holdOption: "true", optionHeld: "false" } });
  e.activate(w); e.drag(w, { x: 4, y: 600 });
  check("F1 hold-option blocks drag tile",
    w.frameGeometry.width === 800 && w.frameGeometry.x === -96);
  check("F1 hold-option shows no preview",
    !e.dbus.some(a => a[3] === "SetTilePreview" && a[4]));
  const w2 = win(G); const e2 = env({ windows: [w2],
    config: { holdOption: "true", optionHeld: "true" } });
  e2.activate(w2); e2.drag(w2, { x: 4, y: 600 });
  check("F1 option held tiles left half",
    w2.frameGeometry.x === 8 && w2.frameGeometry.width === 948);
}
// F2: Esc-cancelled drag (geometry restored, pointer at edge) no tile.
{
  const w = win(G); const e = env({ windows: [w] }); e.activate(w);
  e.drag(w, { x: 4, y: 600 }, { restoreGeo: Object.assign({}, G) });
  check("F2 Esc-cancelled drag does not tile",
    w.frameGeometry.x === 400 && w.frameGeometry.width === 800);
  const fsWin = win(G, { fullScreen: true });
  const e2 = env({ windows: [fsWin] }); e2.activate(fsWin);
  e2.shortcuts["glass-tile-left"].fn();
  check("F2 fullscreen untouched by tile shortcut",
    fsWin.fullScreen === true && fsWin.frameGeometry.width === 800);
  const modal = win(G, { modal: true });
  const e3 = env({ windows: [modal] }); e3.activate(modal);
  e3.shortcuts["glass-tile-left"].fn();
  check("F2 modal window not tiled", modal.frameGeometry.width === 800);
}
// F3: Restore clamps into current work area; minimized not forced;
// Pair never yanks from another Space/output.
{
  const w = win({ x: 1500, y: 200, width: 800, height: 600 });
  const e = env({ windows: [w] }); e.activate(w);
  e.shortcuts["glass-tile-left"].fn();
  e.area = { x: 0, y: 36, width: 1280, height: 700 };
  e.shortcuts["glass-tile-restore"].fn();
  const g = w.frameGeometry;
  check("F3 restore clamped on-screen",
    g.x >= 0 && g.y >= 36 && g.x + g.width <= 1280 &&
    g.y + g.height <= 736);
  const w2 = win(G); const e2 = env({ windows: [w2] });
  e2.activate(w2); e2.shortcuts["glass-tile-left"].fn();
  w2.minimized = true; const before = Object.assign({}, w2.frameGeometry);
  e2.shortcuts["glass-tile-restore"].fn();
  check("F3 restore does not force minimized window",
    w2.frameGeometry.x === before.x);
  const a = win(G), other = win(G, { desktops: ["d2"] });
  const e3 = env({ windows: [a, other] }); e3.activate(a);
  e3.shortcuts["glass-tile-pair"].fn();
  check("F3 pair does not yank other-Space window",
    other.frameGeometry.x === 400 && a.frameGeometry.x === 400);
  const a2 = win(G), mate = win(G);
  const e4 = env({ windows: [a2, mate] }); e4.activate(a2);
  e4.shortcuts["glass-tile-pair"].fn();
  check("F3 pair same Space/output still pairs",
    a2.frameGeometry.x === 8 && mate.frameGeometry.x > 900);
}
// F4: symmetric right edge; shared multi-monitor edge needs 2px.
{
  const w = win(G); const e = env({ windows: [w] }); e.activate(w);
  e.drag(w, { x: 1920 - 16, y: 600 }, { noFinish: true });
  check("F4 right edge symmetric 16px",
    e.lastPreview() && e.lastPreview()[4] === "right");
  const w2 = win(G);
  const e2 = env({ windows: [w2], screens: [
    { geometry: { x: 0, y: 0, width: 1920, height: 1080 } },
    { geometry: { x: 1920, y: 0, width: 1920, height: 1080 } }] });
  e2.activate(w2);
  e2.drag(w2, { x: 1920 - 10, y: 600 }, { noFinish: true });
  check("F4 shared edge 10px does not preview tile",
    !e2.dbus.some(a => a[3] === "SetTilePreview" && a[4]));
}
// F5: manual resize clears stale checkmark.
{
  const w = win(G); const e = env({ windows: [w] }); e.activate(w);
  e.shortcuts["glass-tile-left"].fn();
  w.frameGeometry = { x: 100, y: 100, width: 700, height: 500 };
  w.frameGeometryChanged.fire();
  const st = e.lastState();
  check("F5 manual resize clears zone checkmark", st && st[4] === "");
}
// F6: 3px nudge keeps tile; real drag-out restores clamped size.
{
  const w = win({ x: 400, y: 900, width: 800, height: 600 });
  const e = env({ windows: [w] }); e.activate(w);
  e.shortcuts["glass-tile-left"].fn();
  const tiled = Object.assign({}, w.frameGeometry);
  w.move = true; w.interactiveMoveResizeStarted.fire();
  e.ws.cursorPos = { x: 500, y: 500 };
  w.frameGeometry = Object.assign({}, tiled, { x: tiled.x + 3 });
  w.moveResizedChanged.fire(); w.interactiveMoveResizeFinished.fire();
  const st = e.lastState();
  check("F6 3px nudge keeps tile state", st && st[4] === "left");
  w.interactiveMoveResizeStarted.fire();
  e.ws.cursorPos = { x: 700, y: 950 };
  w.frameGeometry = Object.assign({}, tiled, { x: 300, y: 900 });
  w.moveResizedChanged.fire();
  const g = w.frameGeometry;
  check("F6 drag-out restores size clamped to work area",
    g.width === 800 && g.y + g.height <= 984 && g.x >= 0);
}
// F7: Ctrl+Alt+Down restore chord exists.
{
  const e = env({ windows: [] });
  check("F7 Ctrl+Alt+Down restore chord",
    e.shortcuts["glass-tile-restore"] &&
    e.shortcuts["glass-tile-restore"].chord === "Ctrl+Alt+Down");
}
// F9: narrow work area refuses sub-minimum third; menu clamped.
{
  const w = win(G);
  const e = env({ windows: [w],
    area: { x: 0, y: 36, width: 480, height: 700 } });
  e.activate(w); e.shortcuts["glass-tile-third-l"].fn();
  check("F9 narrow third refused, geometry unchanged",
    w.frameGeometry.width === 800);
  const w2 = win({ x: 0, y: 40, width: 200, height: 400 });
  const e2 = env({ windows: [w2] }); e2.activate(w2);
  e2.shortcuts["glass-tile-menu"].fn();
  const m = e2.dbus.filter(a => a[3] === "OpenTileMenuAt").pop();
  check("F9 tile menu clamped on-screen", m && m[4] >= 8);
}
// F10/keep: duplicate re-apply keeps original prev for Restore.
{
  const w = win(G); const e = env({ windows: [w] }); e.activate(w);
  e.shortcuts["glass-tile-left"].fn();
  e.shortcuts["glass-tile-left"].fn();
  e.shortcuts["glass-tile-restore"].fn();
  check("F10 duplicate re-apply keeps prev",
    w.frameGeometry.x === 400 && w.frameGeometry.width === 800);
}
// F8/F10 static: preview expiry + RM/IC/RT + PlainText/elide.
{
  const wall = fs.readFileSync(path.join(ROOT,
    "shell/qml/Wallpaper.qml"), "utf8");
  const foc = fs.readFileSync(path.join(ROOT,
    "shell/src/focusedapp.cpp"), "utf8");
  const prev = wall.slice(wall.indexOf("id: tilePreview"));
  check("F8 preview behaviours reduceMotion-gated",
    /tilePreview[\s\S]{0,1200}Theme\.reduceMotion/.test(wall));
  check("F8 preview IC/RT strengthening",
    prev.includes("Theme.increaseContrast") &&
    prev.includes("Theme.reduceTransparency"));
  check("F8 preview expiry timer in focusedapp",
    foc.includes("batch877") && /tilePreview.*[Tt]imer|Timer.*tilePreview/s.test(foc));
  check("F10 preview label PlainText + elide",
    prev.includes("Text.PlainText") && prev.includes("elide"));
}
console.log(fail ? fail + " FAIL" : "ALL PASS (" + pass + ")");
process.exit(fail ? 1 : 0);

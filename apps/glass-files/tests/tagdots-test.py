#!/usr/bin/env python3
"""TagDots guard (frontend batch712, Testing batch709 F1-F10).

Extracts the pure JS canonicalisation/cap helpers from
TagDots.qml and runs them under node (when present) against
the batch709 cases: case duplicates, Grey/Gray twins, Finder
order, bidi/format-only tags, hostile input shapes, dot cap.
Static checks pin the host wiring (AT, tooltip, RTL, empty
collapse, Theme.tagColor singleton, no invisible donor).
"""
import pathlib, re, shutil, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (root / p).read_text()
fails = []
def chk(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

td = read("apps/glass-files/qml/TagDots.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
grid = read("apps/glass-files/qml/FileGridCell.qml")
lst = read("apps/glass-files/qml/FileList.qml")
col = read("apps/glass-files/qml/ColumnView.qml")
side = read("apps/glass-files/qml/Sidebar.qml")
info = read("apps/glass-files/qml/GetInfo.qml")

# F9: colour table on Theme singleton, no invisible donor/dead ternary
chk("F9 Theme.tagColor exists", "function tagColor(" in theme)
chk("F9 GetInfo uses Theme.tagColor", "Theme.tagColor(preset.modelData)" in info)
chk("F9 no invisible TagDots donor", "visible: false; tags: []" not in info)
chk("F9 no dead border ternary",
    "preset.activeFocus\n                            || root.currentTags" not in info)
chk("F9 TagDots uses Theme.tagColor", "Theme.tagColor(" in td)
# F3: decorative dots AT-ignored, hosts announce tags
chk("F3 dots Accessible.ignored", "Accessible.ignored: true" in td)
chk("F3 grid description tags", "Accessible.description" in grid and "tagged" in grid)
chk("F3 column description tags", "Accessible.description" in col and "tagged" in col)
chk("F3 sidebar tag role+name+selected",
    "Accessible.role: Accessible.ListItem" in side
    and "Accessible.name: tagItem.modelData" in side
    and "Accessible.selected: root.model.tagFilter === tagItem.modelData" in " ".join(side.split()))
# F4: hover tooltip naming tags, no new control
chk("F4 GlassTooltip on hover", "GlassTooltip" in td and "HoverHandler" in td)
chk("F4 no MouseArea control in TagDots", "MouseArea {" not in td)
# F1: cap + overflow + clip
chk("F1 maxWidth cap + overflow text", "maxWidth" in td and "overflow" in td)
chk("F1 grid passes maxWidth", "maxWidth: parent.width" in grid)
chk("F1 preview passes maxWidth", "maxWidth: parent.width" in col)
# F5: IC/RT + selection aware
_tc = theme.split("function tagColor(")[1][:900] if "function tagColor(" in theme else ""
chk("F5 Theme.tagColor IC/RT step",
    "increaseContrast" in _tc and "reduceTransparency" in _tc)
chk("F5 selected border step", "selected" in td and "border.width" in td)
chk("F5 grid passes selected", "selected: view.selectedRows" in grid)
# F6: RTL
chk("F6 TagDots layoutDirection", "layoutDirection: Qt.application.layoutDirection" in td)
chk("F6 sidebar mirroring", "LayoutMirroring.enabled" in side)
chk("F6 list mirroring", "LayoutMirroring.enabled" in lst)
chk("F6 column mirroring", "LayoutMirroring.enabled" in col)
# F7: empty collapse (grid reserved row kept)
chk("F7 TagDots hidden when empty", "visible: root.count > 0" in td)
chk("F7 preview chip Flow hidden when empty",
    "root.previewTags.length > 0" in col)
chk("F7 list name margin collapses", "dots.width > 0 ? 8 : 0" in lst)
chk("F7 grid reserved row kept", "height: 9" in grid)
# F10: Theme-derived size + RM-gated colour behaviour
chk("F10 dot size from Theme", "Theme.fontSize" in td)
chk("F10 colour Behavior fadeMs", "Behavior on color" in td and "Theme.fadeMs" in td)
chk("batch712 marker", "batch712" in td)

# Behavioural: run extracted pure JS under node.
m = re.search(r"// BEGIN pure tag helpers(.*?)// END pure tag helpers",
              td, re.S)
chk("pure helpers extractable", m is not None)
node = shutil.which("node")
if m and node:
    js = m.group(1) + r"""
const eq=(a,b,n)=>{const x=JSON.stringify(a),y=JSON.stringify(b);
  console.log((x===y?"PASS ":"FAIL ")+n+" "+x); if(x!==y)process.exitCode=1};
eq(canonicalTags(["Red","red","RED"]),["Red"],"case dupes");
eq(canonicalTags(["Grey","Gray","gray"]),["Grey"],"grey/gray twins");
eq(canonicalTags(["Work","work","WORK"]),["Work"],"custom dupes");
eq(canonicalTags(["Blue","work","Red","apple"]),
   ["Red","Blue","apple","work"],"Finder order, customs alpha");
eq(canonicalTags(["\u200e","\u200f","  "]),[],"bidi/blank only = no tag");
eq(canonicalTags(["a\u200eb","c\nd"]),["ab","c d"],"format strip, ctrl space");
eq(canonicalTags(null),[],"null tags");
eq(canonicalTags("red"),[],"string tags not chars");
eq(canonicalTags([null,42,{},["Red"],"Green"]),["Green"],"hostile entries");
eq(canonicalTags(undefined),[],"undefined tags");
eq(visibleDotCount(20,0,9,3),8,"hard cap 8 unbounded host");
eq(visibleDotCount(20,93,9,3),6,"width cap leaves +n room");
eq(visibleDotCount(3,93,9,3),3,"few tags all shown");
eq(visibleDotCount(20,20,9,3),0,"tiny host overflow only");
eq(visibleDotCount(0,93,9,3),0,"empty");
"""
    with tempfile.NamedTemporaryFile("w", suffix=".js", delete=False) as f:
        f.write(js); path = f.name
    r = subprocess.run([node, path], capture_output=True, text=True)
    print(r.stdout, end=""); print(r.stderr, end="", file=sys.stderr)
    chk("node behavioural suite", r.returncode == 0)
elif not node:
    print("SKIP node behavioural (node absent)")

print(f"\n{len(fails)} failure(s)" if fails else "\nall tagdots checks pass")
sys.exit(1 if fails else 0)

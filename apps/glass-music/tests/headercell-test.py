#!/usr/bin/env python3
# HeaderCell sort-logic test (batch787): extract the real
# collate/compare/toggle functions verbatim from Main.qml and
# run them in the QML JS engine against a stub window object.
# Covers batch784 F1 (per-view 3-state sort) and F4 (collation,
# secondary keys, empty-last). Static/harness proof, NOT VM.
import pathlib, re, subprocess, sys, tempfile, os

here = pathlib.Path(__file__).resolve().parent
main = (here.parent / "qml" / "Main.qml").read_text()

def extract(name):
    i = main.index("function %s(" % name)
    j = main.index("{", i); depth = 0
    for k in range(j, len(main)):
        if main[k] == "{": depth += 1
        elif main[k] == "}":
            depth -= 1
            if depth == 0:
                return main[i:k+1]
    raise SystemExit("unbalanced " + name)

funcs = "\n".join(extract(n) for n in
    ["collateKey", "compareText", "trackNo", "compareTracks",
     "toggleSort", "clearSort"])

harness = """
import QtQuick
Item {
    property var win: null
    Component.onCompleted: {
        var fails = 0
        function eq(got, want, name) {
            if (JSON.stringify(got) !== JSON.stringify(want)) {
                console.log("FAIL " + name + " got "
                    + JSON.stringify(got) + " want "
                    + JSON.stringify(want)); fails++
            } else console.log("ok " + name)
        }
        win = { sortByView: {}, sortScope: "songs",
                revealAfterSort: function() {} }
        Object.defineProperty(win, "sortKey", { get: function() {
            var st = win.sortByView[win.sortScope]
            return st ? st.key : "" } })
        Object.defineProperty(win, "sortAscending",
            { get: function() {
                var st = win.sortByView[win.sortScope]
                return st ? st.ascending : true } })
        %s
        win.collateKey = collateKey; win.compareText = compareText
        win.trackNo = trackNo; win.compareTracks = compareTracks
        // F4 collation: numeric, article, diacritics, empty-last
        eq(compareText("Track 2", "Track 10") < 0, true, "numeric")
        eq(compareText("The Beatles", "Cream") < 0, true, "article")
        eq(compareText("Éclair", "Falcon") < 0, true, "diacritic")
        eq(compareText("", "Aardvark") > 0, true, "empty last")
        eq(compareText(undefined, "Aardvark") > 0, true,
           "missing not undefined-string")
        var tracks = [
            {title:"B", artist:"", album:"Zed", track:"2"},
            {title:"A", artist:"Bob", album:"Zed", track:"10"},
            {title:"C", artist:"Ann", album:"Zed", track:"1"}]
        var byAlbum = tracks.slice().sort(function(a,b){
            return compareTracks(a,b,"album",1) })
        eq(byAlbum.map(function(t){return t.title}),
           ["C","A","B"], "album secondary artist+empty last")
        var byArtistDesc = tracks.slice().sort(function(a,b){
            return compareTracks(a,b,"artist",-1) })
        eq(byArtistDesc[2].title, "B", "empty artist last desc")
        // F1 per-view three-state cycle
        toggleSort("title")
        eq([win.sortKey, win.sortAscending], ["title", true],
           "cycle asc")
        toggleSort("title")
        eq([win.sortKey, win.sortAscending], ["title", false],
           "cycle desc")
        win.sortScope = "playlist:Mix"
        eq(win.sortKey, "", "playlist unaffected by Songs sort")
        toggleSort("artist")
        eq(win.sortKey, "artist", "playlist own sort")
        win.sortScope = "songs"
        eq([win.sortKey, win.sortAscending], ["title", false],
           "songs sort remembered")
        toggleSort("title")
        eq(win.sortKey, "", "third click restores view order")
        toggleSort("album"); clearSort()
        eq(win.sortKey, "", "clearSort (Esc)")
        console.log(fails === 0 ? "ALL PASS" : fails + " FAIL")
        Qt.exit(fails === 0 ? 0 : 1)
    }
}
""" % funcs

with tempfile.TemporaryDirectory() as td:
    qml = pathlib.Path(td) / "tst.qml"
    qml.write_text(harness)
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    r = subprocess.run(["qml", str(qml)], env=env,
                       capture_output=True, text=True)
    sys.stdout.write(r.stdout); sys.stderr.write(r.stderr)
    sys.exit(r.returncode)

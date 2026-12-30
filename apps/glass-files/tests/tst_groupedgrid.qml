// Harness for qml/GroupedGrid.qml (Icons/Gallery Group by
// headers): a fake pane view + model drive the real component —
// headers render in section order with cells under them, and
// regrouping to none clears the sections. Needs the GlassUI QML
// module (build/prefix) for Theme/FileIcon; run via
// tests/run-groupedgrid-test.sh.
import QtQuick
import QtTest
TestCase {
    id: tc; visible: true; when: windowShown; name: "GroupedGrid"; width: 500; height: 500
    QtObject { id: fakeModel
        property string groupBy: "kind"
        property int count: 5
        signal groupChanged(); signal pathChanged(); signal sortChanged()
        signal filterChanged(); signal tagsChanged(); signal entriesReordered()
        property var rows: [
            {name:"Folder A", path:"/tmp/a", isDir:true, isImage:false, suffix:"", kind:"Folder", tags:[]},
            {name:"one.png", path:"/tmp/one.png", isDir:false, isImage:true, suffix:"png", kind:"Image", tags:["Red"]},
            {name:"two.png", path:"/tmp/two.png", isDir:false, isImage:true, suffix:"png", kind:"Image", tags:[]},
            {name:"notes.txt", path:"/tmp/notes.txt", isDir:false, isImage:false, suffix:"txt", kind:"Text", tags:[]},
            {name:"log.txt", path:"/tmp/log.txt", isDir:false, isImage:false, suffix:"txt", kind:"Text", tags:[]}]
        function groupSections() {
            return groupBy === "none" ? [{label:"",start:0,count:5}]
                : [{label:"Folder",start:0,count:1},{label:"Image",start:1,count:2},{label:"Text",start:3,count:2}] }
        function entryForRow(r) { return rows[r] }
        function fileUrl(p) { return "file://" + p }
        function openIndex(r) {}
    }
    Item { id: fakeView; anchors.fill: parent
        property var model: fakeModel
        property var selectedRows: [1]
        property bool paneActive: true
        property bool dragging: false
        property bool dragForceCopy: false
        property bool suppressClick: false
        property int folderDropHover: 0
        property var dropHandler: null
        property var springLoader: null
        signal contextRequested(int row, real x, real y)
        function paneActivated() {}
        function pressRow(r, m) {}
        function clickRow(r, m) {}
        function releaseRow(r) {}
        function dragMime(r) { return {} }
        Loader { id: loader; anchors.fill: parent }
    }
    function collect(o, pred, out) {
        if (pred(o)) out.push(o)
        var ch = o.children || []
        for (var i = 0; i < ch.length; i++) collect(ch[i], pred, out)
        return out
    }
    function test_grouped() {
        loader.setSource(Qt.resolvedUrl("../qml/GroupedGrid.qml"),
                         { view: fakeView })
        wait(600)
        verify(loader.item !== null, "GroupedGrid loaded")
        verify(loader.item.grouped, "grouped on")
        var texts = collect(loader.item, function(o){ return o.text !== undefined && o.text !== "" }, [])
                      .map(function(o){ return o.text })
        verify(texts.indexOf("Folder") >= 0 && texts.indexOf("Image") >= 0
               && texts.indexOf("Text") >= 0, "three group headers")
        verify(texts.indexOf("one.png") >= 0 && texts.indexOf("log.txt") >= 0,
               "cells under headers")
        // Header order top to bottom: Folder < Image < Text
        var hdrs = collect(loader.item, function(o){
            return o.visible && (o.text === "Folder" || o.text === "Image" || o.text === "Text") }, [])
        var ys = hdrs.map(function(o){ return o.mapToItem(null, 0, 0).y })
        verify(ys.length === 3 && ys[0] < ys[1] && ys[1] < ys[2], "headers stacked in order")
        // Regroup to none: sections clear, grouped off.
        fakeModel.groupBy = "none"; fakeModel.groupChanged(); wait(300)
        verify(!loader.item.grouped, "grouped off after regroup")
        verify(loader.item.sectionsData.length === 0, "sections cleared")
        fakeModel.groupBy = "kind"; fakeModel.groupChanged(); wait(300)
        verify(loader.item.sectionsData.length === 3, "sections back")
        // Large folder: grouped cells are all instantiated, so
        // past the cap the grid must fall back (virtualised
        // GridView in the owning view) instead of freezing.
        fakeModel.count = 5000; fakeModel.pathChanged(); wait(300)
        verify(!loader.item.grouped, "grouped off past cell cap")
        verify(loader.item.sectionsData.length === 0, "sections cleared past cap")
        fakeModel.count = 5; fakeModel.pathChanged(); wait(300)
        verify(loader.item.grouped, "grouped back under cap")
    }
}

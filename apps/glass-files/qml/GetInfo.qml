import QtQuick
import GlassUI
import GlassFiles
// Inspector: preview, name/kind, metadata rows, real tag editing
// (xattr on the file; refusal surfaces the exact OS error).
GlassPanel {
    id: root
    property int row: -1; radius: Theme.radiusCard; color: Theme.grouped
    property var model: Files // active pane's model (dual pane)
    border.width: 0
    property var currentTags: []
    property var info: ({})
    property string aclPrincipalKind: "user"
    property string applyEnclosedStatus: ""
    property alias flick: infoFlick
    signal quickLookRequested()
    signal openWithRequested()
    signal trashed()
    function refresh() {
        currentTags = row >= 0 ? root.model.tagsForRow(row) : []
        info = row >= 0 ? root.model.infoMap(row) : ({})
    }
    onRowChanged: refresh()
    onModelChanged: refresh()
    Component.onCompleted: refresh()
    Connections { target: root.model as QtObject
        function onTagsChanged() { root.refresh() }
        function onPathChanged() { root.refresh() }
        // A new default app arrives as a notice; keep the
        // "Open with:" row honest without a reselection.
        function onNotice(message) { root.refresh() }
        function onApplyEnclosedProgress(done, total, text) {
            root.applyEnclosedStatus = text } }
    // One inspector metadata row (batch487, testing484 F1-F6):
    // truncated value (Where path) shows the full text in a
    // GlassTooltip and click/right-click copies the full value
    // (wheel is rejected so the inspector Flickable still
    // scrolls); AT reads one StaticText "Label, value"; word
    // wrap capped at 4 lines; disabled dims on the disabled
    // tokens; both-empty collapses; under 180px the label
    // stacks above the value; RTL mirrors label/value sides.
    component MetaRow: Item {
        id: meta
        property string label: ""; property string value: ""
        property bool middle: false
        // Call sites toggle this instead of visible so the
        // both-empty collapse below is never overridden.
        property bool shown: true
        function clean(t) {
            return String(t === null || t === undefined ? "" : t)
                .replace(/[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u202a-\u202e\u2066-\u2069\ufeff]/g, "")
        }
        // Tooltip text wrapped to inspector width: the shared
        // pill centres on the row and the Flickable clips, so
        // a one-line 480px path pill would lose both ends.
        // Break after "/" (paths) or at spaces, <=42 chars.
        function tipWrap(t) {
            if (t.length <= 42) return t
            var parts = t.split(/(?<=\/)|(?<= )/)
            var lines = [], cur = ""
            for (var i = 0; i < parts.length; i++) {
                var seg = parts[i]
                while (seg.length > 42) {
                    if (cur.length > 0) { lines.push(cur); cur = "" }
                    lines.push(seg.slice(0, 42)); seg = seg.slice(42)
                }
                if (cur.length + seg.length > 42 && cur.length > 0) {
                    lines.push(cur); cur = seg
                } else cur += seg
            }
            if (cur.length > 0) lines.push(cur)
            return lines.join("\n")
        }
        readonly property string _label: clean(label)
        readonly property string _value: clean(value)
        readonly property bool _empty: _label.length === 0
                                       && _value.length === 0
        readonly property bool _stacked: width < 180
        readonly property bool _rtl: LayoutMirroring.enabled
        readonly property bool _live: visible && opacity > 0.01
                                      && enabled && !_empty
        readonly property real _labelW: _stacked
            ? Math.max(0, width) : 74
        readonly property real _valueW: _stacked
            ? Math.max(0, width)
            : Math.max(0, width - 82)
        width: parent ? parent.width : 232
        height: _empty ? 0
            : _stacked ? labelText.height + valueText.height + 2
                       : Math.max(labelText.height,
                                  valueText.height)
        visible: shown && !_empty
        LayoutMirroring.childrenInherit: true
        Accessible.role: Accessible.StaticText
        Accessible.name: _label.length > 0 && _value.length > 0
            ? qsTr("%1, %2").arg(_label).arg(_value)
            : (_label.length > 0 ? _label : _value)
        Accessible.onPressAction: meta.copyValue()
        function copyValue() {
            if (!meta._live || meta.value.length === 0) return
            if (root.model && root.model.copyText)
                root.model.copyText(meta.value)
        }
        Text { id: labelText; text: meta._label
            textFormat: Text.PlainText
            visible: meta._label.length > 0
            width: meta._labelW; maximumLineCount: 1
            x: meta._stacked ? 0
               : meta._rtl ? Math.max(0, meta.width - 74) : 0
            y: 0
            color: meta.enabled ? Theme.muted
                                : Theme.disabledText
            font.family: Theme.font
            font.pixelSize: Theme.subhead
            horizontalAlignment: meta._stacked
                ? Text.AlignLeft : Text.AlignRight
            elide: Text.ElideRight
            Accessible.ignored: true }
        Text { id: valueText; text: meta._value
            textFormat: Text.PlainText
            visible: meta._value.length > 0
            width: meta._valueW
            x: meta._stacked ? 0
               : meta._rtl ? 0 : 82
            y: meta._stacked ? labelText.height + 2 : 0
            color: meta.enabled ? Theme.text
                                : Theme.disabledGlyph
            font.family: Theme.font
            font.pixelSize: Theme.subhead
            horizontalAlignment: Text.AlignLeft
            wrapMode: meta.middle ? Text.NoWrap : Text.Wrap
            maximumLineCount: meta.middle ? 1 : 4
            elide: meta.middle ? Text.ElideMiddle
                               : Text.ElideRight
            Accessible.ignored: true }
        MouseArea { id: metaArea; anchors.fill: parent
            enabled: meta._live
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.IBeamCursor
            onClicked: meta.copyValue()
            // Never swallow the wheel: the inspector
            // Flickable must keep scrolling over rows.
            onWheel: function(wheel) { wheel.accepted = false }
            Accessible.ignored: true }
        GlassTooltip {
            above: false
            text: meta.tipWrap(labelText.truncated
                      && valueText.truncated
                ? meta._label + ": " + meta._value
                : labelText.truncated ? meta._label
                : valueText.truncated ? meta._value : "")
            shown: meta._live && metaArea.containsMouse
                   && (labelText.truncated
                       || valueText.truncated) }
    }
    // One Sharing & Permissions class: name + Finder access words,
    // then Read/Write/Execute toggles (real chmod via the backend;
    // disabled with the reason shown when not editable).
    component PermRow: Column {
        id: permRow
        property string who: ""      // owner | group | everyone
        property string cap: ""      // Owner | Group | Everyone
        property string label: ""
        // An empty who/cap/label row is inert (batch359 F7): no
        // caller passes one today, but it must never chmod "::read".
        readonly property bool valid: who.length > 0 && cap.length > 0
                                     && label.length > 0
        readonly property bool editable: valid
            && root.info.canEditPermissions === true
        width: parent ? parent.width : 232; spacing: 4
        Row { width: parent.width; spacing: 8
            Text { width: 74; text: permRow.label
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   horizontalAlignment: Text.AlignRight
                   elide: Text.ElideRight }
            Text { width: Math.max(0, parent.width - 82)
                   text: root.info["perm" + permRow.cap + "Label"] || "—"
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.subhead; elide: Text.ElideRight } }
        // Narrow panel: drop the label-column indent so chips wrap
        // inside the row instead of overflowing it (batch359 F7).
        Flow { x: parent.width >= 200 ? 82 : 0
               width: parent.width - x; spacing: 6
            Repeater { model: [["read", qsTr("Read")],
                               ["write", qsTr("Write")],
                               ["execute", qsTr("Execute")]]
                delegate: Rectangle { id: permChip
                    required property var modelData
                    readonly property bool on:
                        root.info["perm" + permRow.cap
                                  + permChip.modelData[0].charAt(0).toUpperCase()
                                  + permChip.modelData[0].slice(1)] === true
                    property bool _permChip: true
                    property bool _spaceHeld: false
                    // Last value sent but not yet reflected in
                    // root.info; a fast second toggle flips from
                    // this, never re-sends the same chmod (F3).
                    property var _pending: null
                    property int _pendingRow: -1
                    objectName: "localFocus"
                    activeFocusOnTab: permRow.editable
                    // Hidden/disabled ancestor: focus can outlive
                    // visibility, so every activation route checks
                    // the whole chain (batch359 F2).
                    function live() {
                        var it = permChip
                        while (it) {
                            if (it.visible === false
                                    || it.enabled === false)
                                return false
                            it = it.parent
                        }
                        return true
                    }
                    function toggle() {
                        if (!permRow.editable || !permChip.live())
                            return
                        var base = (permChip._pending !== null
                                    && permChip._pendingRow === root.row)
                                   ? permChip._pending : permChip.on
                        var next = !base
                        permChip._pending = next
                        permChip._pendingRow = root.row
                        pendingClear.restart()
                        root.model.setPermissionForRow(
                            root.row, permRow.who,
                            permChip.modelData[0], next) }
                    onOnChanged: if (permChip._pending === permChip.on)
                                     permChip._pending = null
                    Timer { id: pendingClear; interval: 800
                        // Refused/lagging write: forget the pending
                        // value so a later click can retry.
                        onTriggered: permChip._pending = null }
                    // Roving focus over the existing permission
                    // chips only (batch359 F5) — no new controls.
                    function _chips() {
                        var out = []
                        function walk(it) {
                            if (!it) return
                            if (it._permChip === true
                                    && it.activeFocusOnTab
                                    && it.live())
                                out.push(it)
                            var ch = it.children || []
                            for (var i = 0; i < ch.length; i++)
                                walk(ch[i])
                        }
                        walk(root.contentItem || root)
                        out.sort(function(a, b) {
                            var pa = a.mapToItem(null, 0, 0)
                            var pb = b.mapToItem(null, 0, 0)
                            return Math.abs(pa.y - pb.y) > 4
                                   ? pa.y - pb.y : pa.x - pb.x })
                        return out
                    }
                    function _rove(step) {
                        var all = permChip._chips()
                        var i = all.indexOf(permChip)
                        if (i < 0 || all.length === 0) return
                        all[(i + step + all.length) % all.length]
                            .forceActiveFocus()
                    }
                    function _typeAhead(ch) {
                        var all = permChip._chips()
                        var i = all.indexOf(permChip)
                        for (var n = 1; n <= all.length; n++) {
                            var c = all[(i + n) % all.length]
                            if (c.modelData[1].charAt(0).toLowerCase()
                                    === ch) {
                                c.forceActiveFocus(); return }
                        }
                    }
                    function _escapeFocus() {
                        // Panel/content takes focus back (F5); the
                        // Flickable in app, the panel root otherwise.
                        if (root.flick) { root.flick.forceActiveFocus(); return }
                        if (root.forceActiveFocus
                                && root.contentItem === undefined) {
                            root.forceActiveFocus(); return }
                        permChip.focus = false
                    }
                    onActiveFocusChanged: {
                        if (permChip.activeFocus)
                            Theme.noteFocusArrival()
                        else permChip._spaceHeld = false }
                    // Mac checkbox grammar (batch359 F1, GlassButton
                    // precedent): Space arms on down, fires once on
                    // up, auto-repeat never, Esc cancels while held;
                    // Return/Enter fire on down without repeat.
                    Keys.onPressed: event => {
                        Theme.noteKeyboard()
                        if (event.key === Qt.Key_Escape) {
                            if (permChip._spaceHeld)
                                permChip._spaceHeld = false
                            else permChip._escapeFocus()
                            event.accepted = true; return }
                        if (!permRow.editable) return
                        if (event.key === Qt.Key_Space) {
                            if (!event.isAutoRepeat)
                                permChip._spaceHeld = true
                            event.accepted = true
                        } else if (event.key === Qt.Key_Return
                                || event.key === Qt.Key_Enter) {
                            if (!event.isAutoRepeat) permChip.toggle()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Right
                                || event.key === Qt.Key_Down) {
                            permChip._rove(1); event.accepted = true
                        } else if (event.key === Qt.Key_Left
                                || event.key === Qt.Key_Up) {
                            permChip._rove(-1); event.accepted = true
                        } else if (event.text.length === 1
                                && /[a-z]/i.test(event.text)) {
                            permChip._typeAhead(
                                event.text.toLowerCase())
                            event.accepted = true }
                    }
                    Keys.onReleased: event => {
                        if (event.key !== Qt.Key_Space
                                || event.isAutoRepeat) return
                        if (permChip._spaceHeld) permChip.toggle()
                        permChip._spaceHeld = false
                        event.accepted = true }
                    width: permText.implicitWidth + 18; height: 22
                    radius: 11
                    // Pressed-off must not paint as ON, and drag-off
                    // un-highlights (batch359 F4): selection only
                    // for a truly-on chip; press/arm is hover ink.
                    color: !permRow.editable
                           ? Theme.disabledCapsule
                           : permChip.on ? Theme.selection
                           : (permArea.pressed && permArea.containsMouse)
                                     || permChip._spaceHeld
                                 ? Theme.capsuleHover
                           : permArea.containsMouse ? Theme.capsuleHover
                                         : Theme.capsule
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } }
                    border.width: 1
                    // Ring for keyboard modality only; a mouse click
                    // focuses without the stuck ring (batch359 F3).
                    border.color: permChip.activeFocus
                                  && Theme.keyboardNavigation
                                  ? Theme.focusRing
                                  : permChip.on ? Theme.accentText
                                                : Theme.hairline
                    Text { id: permText; anchors.centerIn: parent
                           text: permChip.modelData[1]
                           color: permRow.editable
                                  ? Theme.text : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.caption
                           font.weight: permChip.on ? Font.DemiBold
                                                    : Font.Normal }
                    MouseArea { id: permArea; anchors.fill: parent
                                hoverEnabled: true
                                preventStealing: true
                                enabled: permRow.editable
                                onPressed: {
                                    Theme.noteMouseFocus()
                                    permChip.forceActiveFocus() }
                                onClicked: permChip.toggle() }
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: qsTr("%1 %2")
                        .arg(permRow.label)
                        .arg(permChip.modelData[1])
                    Accessible.checked: permChip.on
                    // Read-only chips are not AT-focusable and carry
                    // the reason (batch359 F6).
                    Accessible.focusable: permRow.editable
                    Accessible.description: permRow.editable ? ""
                        : (root.info.permEditWhy || qsTr("Read-only"))
                    Accessible.onToggleAction: permChip.toggle() } } } }
    // One editable ACL entry (named user/group, owning group or
    // mask): label + effective perms when the mask caps it, then
    // Read/Write/Execute chips and Remove for named entries.
    // Real setxattr via the backend, verified there by re-read.
    component AclRow: Column {
        id: aclRow
        property var entry: ({})
        // "access" edits this item; "default" edits what new
        // items in this folder inherit.
        property string scope: "access"
        width: parent ? parent.width : 232; spacing: 4
        Row { width: parent.width; spacing: 8
            Text { width: 74; text: aclRow.entry.label || ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   horizontalAlignment: Text.AlignRight
                   wrapMode: Text.Wrap }
            Text { width: parent.width - 82
                   text: aclRow.entry.effective || ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption
                   elide: Text.ElideRight } }
        Flow { x: 82; width: parent.width - 82; spacing: 6
            Repeater { model: [["read", qsTr("Read"), 4],
                               ["write", qsTr("Write"), 2],
                               ["execute", qsTr("Execute"), 1]]
                delegate: Rectangle { id: aclChip
                    required property var modelData
                    readonly property bool on:
                        aclRow.entry[aclChip.modelData[0]] === true
                    objectName: "localFocus"
                    activeFocusOnTab: root.info.canEditPermissions === true
                    Keys.onSpacePressed: aclChip.toggle()
                    Keys.onReturnPressed: aclChip.toggle()
                    Keys.onEnterPressed: aclChip.toggle()
                    function toggle() {
                        if (root.info.canEditPermissions !== true)
                            return
                        var perms = aclChip.on
                            ? aclRow.entry.perms
                                  & ~aclChip.modelData[2]
                            : aclRow.entry.perms
                                  | aclChip.modelData[2]
                        if (aclRow.scope === "default")
                            root.model.setDefaultAclEntryForRow(
                                root.row, aclRow.entry.tag,
                                aclRow.entry.id, perms)
                        else
                            root.model.setAclEntryForRow(
                                root.row, aclRow.entry.tag,
                                aclRow.entry.id, perms) }
                    width: aclText.implicitWidth + 18; height: 22
                    radius: 11
                    // No blanket 0.45 opacity when read-only: it put
                    // the label under 4.5:1 (permChip above already
                    // uses the disabled tokens; mirror it).
                    color: root.info.canEditPermissions !== true
                           ? Theme.disabledCapsule
                           : aclArea.pressed ? Theme.selection
                           : aclChip.on ? Theme.selection
                           : aclArea.containsMouse ? Theme.capsuleHover
                                                   : Theme.capsule
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } }
                    border.width: aclChip.activeFocus ? 1 : 1
                    border.color: aclChip.activeFocus ? Theme.focusRing
                                  : aclChip.on ? Theme.accentText
                                               : Theme.hairline
                    Text { id: aclText; anchors.centerIn: parent
                           text: aclChip.modelData[1]
                           color: root.info.canEditPermissions === true
                                  ? Theme.text : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.caption
                           font.weight: aclChip.on ? Font.DemiBold
                                                   : Font.Normal }
                    MouseArea { id: aclArea; anchors.fill: parent
                                hoverEnabled: true
                                enabled: root.info.canEditPermissions === true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: aclChip.toggle() }
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: qsTr("%1 %2")
                        .arg(aclRow.entry.label || "")
                        .arg(aclChip.modelData[1])
                    Accessible.checked: aclChip.on
                    // AT toggle was missing (permChip has it):
                    // screen-reader press did nothing here.
                    Accessible.onToggleAction: aclChip.toggle() } }
            GlassButton { visible: aclRow.entry.removable === true
                          label: qsTr("Remove"); danger: true
                          enabled: root.info.canEditPermissions === true
                          onClicked: aclRow.scope === "default"
                              ? root.model
                                    .removeDefaultAclEntryForRow(
                                        root.row,
                                        aclRow.entry.tag,
                                        aclRow.entry.id)
                              : root.model.removeAclEntryForRow(
                                    root.row, aclRow.entry.tag,
                                    aclRow.entry.id) } }
    }
    Text { visible: root.row < 0; anchors.centerIn: parent
           width: parent.width - 32; horizontalAlignment: Text.AlignHCenter
           wrapMode: Text.Wrap
           text: qsTr("Select a file to preview it here.")
           color: Theme.muted; font.family: Theme.font
           font.pixelSize: Theme.callout; lineHeight: 1.35 }
    Flickable { id: infoFlick; anchors.fill: parent; clip: true
        visible: root.row >= 0
        contentHeight: col.implicitHeight + 28
        Column { id: col; anchors.left: parent.left; anchors.right: parent.right
            anchors.margins: 16; y: 16; spacing: 10
            visible: root.row >= 0
            Item { width: parent.width; height: 128
                Rectangle { anchors.fill: parent
                            radius: Theme.radiusMedia
                            color: Theme.capsule; clip: true
                    Image { id: previewImg
                        anchors.fill: parent; anchors.margins: 6
                        visible: root.info.isImage === true
                        source: visible
                                ? root.model.fileUrl(root.info.path) : ""
                        asynchronous: true; cache: true
                        fillMode: Image.PreserveAspectFit
                        sourceSize.width: 464
                        sourceSize.height: 256 } }
                FileIcon { anchors.centerIn: parent
                    visible: root.info.isImage !== true
                             || previewImg.status === Image.Error
                    width: 88; height: 88
                    name: root.info.name || ""; suffix: root.info.suffix || ""
                    kind: root.info.kind || ""; isDir: root.info.isDir === true
                    iconSource: root.info.iconUrl || "" } }
            Text { width: parent.width; text: root.info.displayName || root.info.name || ""
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.title3; font.weight: Font.DemiBold
                wrapMode: Text.Wrap; maximumLineCount: 3
                elide: Text.ElideMiddle }
            Text { width: parent.width
                text: (root.info.kind || "") + " · " + (root.info.size || "")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead; elide: Text.ElideRight }
            Text { width: parent.width; wrapMode: Text.Wrap
                visible: (root.info.contentKind || "").length > 0
                text: qsTr("Identified from its contents; the name "
                           + "suggests %1.")
                      .arg(root.info.extensionKind || "")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.caption }
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            MetaRow { label: qsTr("Modified"); value: root.info.modified || "—" }
            MetaRow { label: qsTr("Created"); value: root.info.created || "—" }
            MetaRow { label: qsTr("Where"); middle: true
                      value: root.info.where || "—" }
            MetaRow { shown: root.info.isDir === true
                label: qsTr("Items"); value: String(root.info.items || 0) }
            MetaRow { label: qsTr("Access")
                value: (root.info.readable ? qsTr("Read") : qsTr("No read"))
                       + (root.info.writable ? qsTr(" & Write") : "") }
            MetaRow { shown: root.info.isDir !== true
                label: qsTr("Open with")
                value: root.info.defaultApp
                       ? String(root.info.defaultApp)
                       : qsTr("No default app") }
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            Text { text: qsTr("Sharing & Permissions"); color: Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold }
            MetaRow { label: qsTr("Owner")
                      value: root.info.owner || "—" }
            MetaRow { label: qsTr("Group")
                      value: root.info.group || "—" }
            MetaRow { label: qsTr("Mode")
                      value: (root.info.permSymbolic || "—")
                             + "  (" + (root.info.permMode || "—") + ")" }
            PermRow { who: "owner"; cap: "Owner"; label: qsTr("Owner") }
            PermRow { who: "group"; cap: "Group"; label: qsTr("Group") }
            PermRow { who: "everyone"; cap: "Everyone"
                      label: qsTr("Everyone") }
            Text { visible: root.info.canEditPermissions !== true
                            && (root.info.permEditWhy || "").length > 0
                   width: parent.width; wrapMode: Text.Wrap
                   text: root.info.permEditWhy || ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            // POSIX ACL beyond the mode classes: named users/
            // groups, owning group and mask are editable here
            // (real setxattr, verified by the backend); the
            // folder default ACL below is editable the same way.
            Text { visible: root.info.hasAcl === true
                   text: qsTr("Access control list")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold }
            Text { visible: root.info.hasAcl === true
                   width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("With an ACL, the Group row above "
                              + "edits the mask — the cap on "
                              + "named and owning-group access.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            Repeater { model: root.info.aclEntries || []
                delegate: AclRow { required property var modelData
                                   entry: modelData } }
            // Add a named user/group by name or numeric id.
            // Granted Read (folders also Execute, so the
            // principal can open what they can list); widen
            // with the chips afterwards.
            Row { visible: root.info.canEditPermissions === true
                           && (root.info.aclNote || "").length === 0
                  spacing: 6
                Repeater { model: [["user", qsTr("User")],
                                   ["group", qsTr("Group")]]
                    delegate: Rectangle { id: kindChip
                        required property var modelData
                        readonly property bool on:
                            root.aclPrincipalKind
                                === kindChip.modelData[0]
                        width: kindText.implicitWidth + 18
                        height: 22; radius: 11
                        activeFocusOnTab: true
                        Keys.onSpacePressed:
                            root.aclPrincipalKind = kindChip.modelData[0]
                        Keys.onReturnPressed:
                            root.aclPrincipalKind = kindChip.modelData[0]
                        Keys.onEnterPressed:
                            root.aclPrincipalKind = kindChip.modelData[0]
                        color: kindArea.pressed ? Theme.selection
                               : kindChip.on ? Theme.selection
                               : kindArea.containsMouse
                                 ? Theme.capsuleHover : Theme.capsule
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } }
                        border.width: kindChip.activeFocus ? 1 : 1
                        border.color: kindChip.activeFocus ? Theme.focusRing
                                      : kindChip.on ? Theme.accentText
                                                  : Theme.hairline
                        Text { id: kindText; anchors.centerIn: parent
                               text: kindChip.modelData[1]
                               color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.caption
                               font.weight: kindChip.on
                                   ? Font.DemiBold : Font.Normal }
                        MouseArea { id: kindArea; anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.aclPrincipalKind =
                                kindChip.modelData[0] }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: kindChip.modelData[1]
                        Accessible.checked: kindChip.on } } }
            Row { visible: root.info.canEditPermissions === true
                           && (root.info.aclNote || "").length === 0
                  spacing: 8
                GlassTextField { id: aclName; width: 140
                    placeholder: root.aclPrincipalKind === "user"
                        ? qsTr("User name or id")
                        : qsTr("Group name or id")
                    onAccepted: aclAdd.clicked() }
                GlassButton { id: aclAdd; label: qsTr("Add")
                    onClicked: {
                        if (aclName.text.trim().length === 0)
                            return
                        if (root.model.addAclEntryForRow(
                                root.row, root.aclPrincipalKind,
                                aclName.text,
                                root.info.isDir === true ? 5 : 4))
                            aclName.text = "" } } }
            // Folder default ACL: inherited by new items,
            // editable like the access ACL above (owner and
            // everyone included — no mode row owns them here).
            Text { visible: root.info.isDir === true
                            && root.info.hasDefaultAcl === true
                   text: qsTr("Default access control list")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold }
            Text { visible: root.info.isDir === true
                            && root.info.hasDefaultAcl === true
                   width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("New items created in this folder "
                              + "inherit these entries.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            Repeater { model: root.info.aclDefaultEntries || []
                delegate: AclRow { required property var modelData
                                   entry: modelData
                                   scope: "default" } }
            Row { visible: root.info.isDir === true
                           && root.info.canEditPermissions === true
                           && (root.info.aclNote || "").length === 0
                  spacing: 8
                GlassTextField { id: aclDefaultName; width: 112
                    placeholder: root.aclPrincipalKind === "user"
                        ? qsTr("Default user name or id")
                        : qsTr("Default group name or id")
                    onAccepted: aclDefaultAdd.clicked() }
                GlassButton { id: aclDefaultAdd
                    label: qsTr("Add default")
                    onClicked: {
                        if (aclDefaultName.text.trim().length === 0)
                            return
                        if (root.model.addDefaultAclEntryForRow(
                                root.row, root.aclPrincipalKind,
                                aclDefaultName.text, 5))
                            aclDefaultName.text = "" } } }
            Text { visible: (root.info.aclNote || "").length > 0
                   width: parent.width; wrapMode: Text.Wrap
                   text: root.info.aclNote || ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            // Apply to enclosed items (Finder grammar): the
            // whole tree takes this folder's permissions/ACL,
            // subfolders its default ACL too. Confirmed first
            // — it rewrites every enclosed item and cannot be
            // undone; the backend counts aliases skipped,
            // items not owned and failures in its summary.
            GlassButton { visible: root.info.isDir === true
                                   && root.info
                                          .canEditPermissions
                                      === true
                          width: parent.width
                          label: qsTr("Apply to enclosed items")
                          onClicked: applyEnclosedAlert.open() }
            Text { visible: root.applyEnclosedStatus.length > 0
                   width: parent.width; wrapMode: Text.Wrap
                   text: root.applyEnclosedStatus
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            GlassAlert { id: applyEnclosedAlert
                title: qsTr("Apply to enclosed items?")
                message: qsTr("Every item inside “%1” will take "
                              + "this folder's permissions and "
                              + "access control list, and "
                              + "subfolders will take its "
                              + "default access control list "
                              + "(or lose their own if this "
                              + "folder has none). Aliases are "
                              + "skipped, items you do not own "
                              + "are left alone, and files that "
                              + "are not programs will not gain "
                              + "Execute. This cannot be undone.")
                             .arg(root.info.name || "")
                confirmLabel: qsTr("Apply")
                destructive: true
                onConfirmed: {
                    var result = root.model
                        .applyPermissionsToEnclosedForRow(root.row)
                    root.applyEnclosedStatus =
                        result.summary || ""
                    root.refresh() } }
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            Text { visible: root.info.inArchiveEntry === true
                   width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("Inside an archive, browsed read-only. Extract it to rename, tag or trash its contents.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            Text { visible: root.info.inArchiveEntry !== true
                   text: qsTr("Tags"); color: Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold }
            Flow { visible: root.info.inArchiveEntry !== true
                   width: parent.width; spacing: 6
                Repeater { model: root.currentTags
                    delegate: Rectangle { id: chip
                        required property string modelData
                        width: Math.min(chipText.implicitWidth + 34,
                                        parent.width); height: 24
                        radius: height / 2
                        activeFocusOnTab: true
                        function remove() {
                            root.model.setTagsForRow(root.row,
                                root.currentTags.filter(
                                    function(t) {
                                        return t !== chip.modelData })) }
                        Keys.onSpacePressed: remove()
                        Keys.onReturnPressed: remove()
                        Keys.onEnterPressed: remove()
                        Keys.onDeletePressed: remove()
                        color: chipArea.pressed ? Theme.selection
                             : chipArea.containsMouse
                               ? Theme.capsuleHover : Theme.capsule
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } }
                        border.color: chip.activeFocus
                                      ? Theme.focusRing : Theme.hairline
                        border.width: chip.activeFocus ? 1 : 1
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Remove tag %1")
                                              .arg(chip.modelData)
                        Accessible.onPressAction: remove()
                        Text { id: chipText; anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.right: parent.right
                            anchors.rightMargin: 22; elide: Text.ElideRight
                            anchors.verticalCenter: parent.verticalCenter
                            text: chip.modelData; color: Theme.text
                            font.family: Theme.font; font.pixelSize: Theme.subhead }
                        GlassIcon { anchors.right: parent.right
                            anchors.rightMargin: 7
                            anchors.verticalCenter: parent.verticalCenter
                            name: "x"; width: 10; height: 10
                            color: chipArea.containsMouse
                                   ? Theme.text : Theme.muted }
                        MouseArea { id: chipArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: chip.remove() } } } }
            Row { visible: root.info.inArchiveEntry !== true
                  spacing: 6
                Repeater { model: ["Red", "Orange", "Yellow", "Green", "Blue", "Purple", "Grey"]
                    delegate: Rectangle { id: preset
                        required property string modelData
                        width: 18; height: 18; radius: 9
                        activeFocusOnTab: true
                        function toggle() { presetArea.clicked(null) }
                        Keys.onSpacePressed: toggle()
                        Keys.onReturnPressed: toggle()
                        Keys.onEnterPressed: toggle()
                        scale: presetArea.pressed && !Theme.reduceMotion
                               ? Theme.pressScaleIcon
                               : presetArea.containsMouse
                                 && !Theme.reduceMotion ? 1.12 : 1
                        Behavior on scale { NumberAnimation {
                            // Scale value is RM-gated; the return
                            // trip must not animate under RM either.
                            duration: Theme.reduceMotion
                                      ? 0 : Theme.hoverMs
                            easing.type: Easing.OutCubic } }
                        color: dots.tagColor(preset.modelData)
                        border.color: preset.activeFocus ? Theme.focusRing
                            : root.currentTags.indexOf(preset.modelData) >= 0
                                      ? Theme.text : Theme.hairline
                        border.width: preset.activeFocus
                            || root.currentTags.indexOf(preset.modelData) >= 0
                            ? 1 : 1
                        Accessible.role: Accessible.CheckBox
                        Accessible.name: qsTr("%1 tag").arg(preset.modelData)
                        Accessible.checked:
                            root.currentTags.indexOf(preset.modelData) >= 0
                        Accessible.onToggleAction: toggle()
                        MouseArea { id: presetArea; anchors.fill: parent
                            anchors.margins: -3
                            hoverEnabled: true; onClicked: {
                            if (root.currentTags.indexOf(preset.modelData) >= 0)
                                root.model.setTagsForRow(root.row, root.currentTags.filter(
                                    function(t) { return t !== preset.modelData }))
                            else root.model.setTagsForRow(root.row,
                                root.currentTags.concat([preset.modelData])) } } } }
                TagDots { id: dots; visible: false; tags: [] } }
            Row { visible: root.info.inArchiveEntry !== true
                  spacing: 8
                GlassTextField { id: newTag; width: 140
                    placeholder: qsTr("Custom tag"); onAccepted: addButton.clicked() }
                GlassButton { id: addButton; label: qsTr("Add")
                    enabled: newTag.text.trim().length > 0
                    onClicked: {
                    if (newTag.text.trim().length === 0) return
                    root.model.setTagsForRow(root.row, root.currentTags.concat([newTag.text.trim()]))
                    newTag.text = "" } } }
            Row { width: parent.width; spacing: 8
                GlassButton { width: (parent.width - 8) / 2
                    label: qsTr("Open"); primary: true
                    onClicked: root.model.openIndex(root.row) }
                GlassButton { width: (parent.width - 8) / 2
                    label: qsTr("Quick Look")
                    onClicked: root.quickLookRequested() } }
            GlassButton { width: parent.width
                label: qsTr("Open With…")
                onClicked: root.openWithRequested() }
            GlassButton { visible: root.info.inArchiveEntry !== true
                width: parent.width
                label: qsTr("Move to Trash"); danger: true
                onClicked: { root.model.trashIndex(root.row); root.trashed() } }
        }
    }
}

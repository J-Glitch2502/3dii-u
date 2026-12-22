// The 3Dii U Builder window, 2.0. `app` (gui.py's App) holds what it shows and does what its buttons ask; `T` is the theme: fonts, and the
// light and dark colours of this window under T.modern. A console launcher's look: soft colour behind frosted glass, a bar on top with the page
// and the time, a dock of the pages at the bottom, and a ring of colour round what's chosen. Pages: your games (the library), the open game,
// builds (the running one, the queue and the history), the compatibility list, settings and help. It plays a click for what's pressed and
// an ambient loop behind it (sounds.py), each switched in Settings. The layout follows the window's size; questions come up inside the window.
// Every text the window shows goes through tr(), which looks it up in app.strings (lang/<code>.json): missing ones stay English.
import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import QtQuick.Controls.Basic
import QtQuick.Effects

ApplicationWindow {
    id: win
    width: 1280
    height: 720
    minimumWidth: 960
    minimumHeight: 540
    visible: false  // gui.run() sizes it to its screen and shows it, so a check can load it unseen
    title: "3Dii U Builder"
    font.family: T.font
    color: pal.bgBottom

    readonly property var pal: withTheme(app.dark ? T.modern.dark : T.modern.light, app.colorTheme, app.dark)
    // colour themes (Settings, Appearance), as the C# window has them (cswindow/Ui.cs, Pal.Themes): the ring, the accent and the backdrop of
    // each, over the palette. "d:" keys are dark-only, "l:" light-only, plain keys both.
    readonly property var themes: [
        { id: "default", name: "Default", c: {} },
        { id: "ocean", name: "Ocean", c: { ring1: "#00b4d8", ring2: "#0077b6", ring3: "#48cae4", accent: "#0077b6", "l:accentText": "#005f8f", "d:accentText": "#5fd0f2",
            "l:navActive": "#dff3fb", "d:navActive": "#12384a", "l:bubble1": "#90e0ef", "l:bubble2": "#48cae4", "l:bubble3": "#caf0f8",
            "d:bubble1": "#0b4f6c", "d:bubble2": "#0a6a8a", "d:bubble3": "#1d4e63", "l:bgTop": "#e6f6fb", "l:bgBottom": "#eef4fb", "d:bgTop": "#0f1d26", "d:bgBottom": "#0e1a24" } },
        { id: "forest", name: "Forest", c: { ring1: "#2ecc71", ring2: "#16a085", ring3: "#a3d977", accent: "#16a085", "l:accentText": "#0e7a63", "d:accentText": "#5fe0b4",
            "l:navActive": "#dff5ea", "d:navActive": "#173b2b", "l:bubble1": "#a8e6cf", "l:bubble2": "#dcedc1", "l:bubble3": "#ffd3b6",
            "d:bubble1": "#1e6b4f", "d:bubble2": "#3d5e2a", "d:bubble3": "#5e4630", "l:bgTop": "#eaf7f0", "l:bgBottom": "#f3f8ec", "d:bgTop": "#111f19", "d:bgBottom": "#161d14" } },
        { id: "sunset", name: "Sunset", c: { ring1: "#ff9a3c", ring2: "#ff5e62", ring3: "#ffc94d", accent: "#e8590c", "l:accentText": "#c2410c", "d:accentText": "#ffb37a",
            "l:navActive": "#fff0e3", "d:navActive": "#3d2412", "l:bubble1": "#ffd3a5", "l:bubble2": "#fd9e9e", "l:bubble3": "#ffe8a3",
            "d:bubble1": "#7a4520", "d:bubble2": "#7a2f35", "d:bubble3": "#6b5520", "l:bgTop": "#fff3ea", "l:bgBottom": "#fdf0f3", "d:bgTop": "#21160f", "d:bgBottom": "#221318" } },
        { id: "berry", name: "Berry", c: { ring1: "#b15cff", ring2: "#ff4fa3", ring3: "#7c5cff", accent: "#9b3fd6", "l:accentText": "#7a2fb0", "d:accentText": "#d6a2ff",
            "l:navActive": "#f3e6fb", "d:navActive": "#2f1f40", "l:bubble1": "#e0b3ff", "l:bubble2": "#ffb3d9", "l:bubble3": "#c3b3ff",
            "d:bubble1": "#5a2d7a", "d:bubble2": "#7a2d5a", "d:bubble3": "#3d2d7a", "l:bgTop": "#f6eefb", "l:bgBottom": "#fbeef5", "d:bgTop": "#1b1426", "d:bgBottom": "#241424" } },
        { id: "console", name: "Console white", c: { ring1: "#3dbdd6", ring2: "#2fb4cc", ring3: "#9fdde8", accent: "#2fb4cc", "l:accentText": "#1f8fa5", "d:accentText": "#7fdcec",
            "l:navActive": "#e3f6f9", "d:navActive": "#163a42", "l:bubble1": "#d7e3e6", "l:bubble2": "#c8f0f6", "l:bubble3": "#eef1f0",
            "d:bubble1": "#2c3a3e", "d:bubble2": "#1d4a52", "d:bubble3": "#2a3134", "l:bgTop": "#ffffff", "l:bgBottom": "#eef1f0", "d:bgTop": "#1d2326", "d:bgBottom": "#171c1f" } },
        { id: "handheld", name: "Handheld red", c: { ring1: "#e4002b", ring2: "#ff5a5f", ring3: "#ff9aa2", accent: "#d6394b", "l:accentText": "#c9283c", "d:accentText": "#ff8a96",
            "l:navActive": "#fde8ea", "d:navActive": "#4a1c24", "l:bubble1": "#ffd1d6", "l:bubble2": "#f0f0f0", "l:bubble3": "#ffe3e6",
            "d:bubble1": "#5e1d27", "d:bubble2": "#3a3a3a", "d:bubble3": "#4a2a2e", "l:bgTop": "#ffffff", "l:bgBottom": "#f6eff0", "d:bgTop": "#1f1517", "d:bgBottom": "#1a1416" } }
    ]
    function withTheme(base, id, dark) {
        const t = themes.find(x => x.id === id)
        if (!t) return base
        const o = Object.assign({}, base)
        for (const k in t.c) {
            if (k.startsWith("d:")) { if (dark) o[k.slice(2)] = t.c[k] }
            else if (k.startsWith("l:")) { if (!dark) o[k.slice(2)] = t.c[k] }
            else o[k] = t.c[k]
        }
        return o
    }
    function themeColor(id, key) { return withTheme(app.dark ? T.modern.dark : T.modern.light, id, app.dark)[key] }
    // Your games' order and filter, the starred games first (gui.py keeps them, as the C# window's Prefs)
    function statusRank(st) { return st === "Complete" ? 0 : st === "Plays" ? 1 : st === "Limited" ? 2 : 3 }
    function isFavorite(path) { return app.favorites.indexOf(path) >= 0 }
    // read once: QML fetches a list property again from Python for every element it looks at, seconds with hundreds of games
    readonly property var library: { app.library; return app.libraryNow() }
    function libraryShown(g, filter) {
        switch (filter) {
        case "plays": return g.status === "Plays" || g.status === "Complete"
        case "built": return !!g.built
        case "notbuilt": return !g.built
        case "outdated": return !!g.stale
        case "favorites": return isFavorite(g.path)
        default: return true
        }
    }
    function libraryOrdered(games) {
        let list = games.slice()
        const byName = (a, b) => a.name.toLowerCase().localeCompare(b.name.toLowerCase())
        if (app.librarySort === "name") list.sort(byName)
        else if (app.librarySort === "status") list.sort((a, b) => statusRank(a.status) - statusRank(b.status) || byName(a, b))
        else if (app.librarySort === "built") list.sort((a, b) => (b.lastWhen || "").localeCompare(a.lastWhen || ""))
        else list.reverse()  // the library keeps the newest last
        const fav = list.filter(g => isFavorite(g.path))
        return fav.concat(list.filter(g => !isFavorite(g.path)))
    }
    // a build's statistics (the Builds page), from the builds the Builder remembers
    function duration(seconds) {
        const h = Math.floor(seconds / 3600), m = Math.floor((seconds % 3600) / 60)
        return seconds >= 3600 ? h + " h " + (m < 10 ? "0" : "") + m + " min" : seconds >= 60 ? Math.round(seconds / 60) + " min" : Math.round(seconds) + " s"
    }
    readonly property bool blocked: dialogLayer.visible  // the shortcuts and the pages wait while a question is open
    property string page: "games"
    onPageChanged: app.playSound("page")
    readonly property bool restarting: app.updateState === "restarting"
    readonly property bool busy: app.building || app.queueRunning || restarting  // the game controls wait while a build runs or the new version starts
    property bool showLog: false
    property int openFaq: -1
    readonly property bool narrow: width < 1100
    // light effects (Settings > Graphics, and always with Qt's software painter): no blur, no shadows, no masks, nothing drifting
    readonly property bool lite: app.liteGraphics
    readonly property bool missingFiles: !app.otpOk || !app.sysOk || (app.keysNeeded && !app.keysOk)
    property Item lastFocus: null
    onActiveFocusItemChanged: if (activeFocusItem && !blocked) lastFocus = activeFocusItem
    onBlockedChanged: if (!blocked) Qt.callLater(() => { if (lastFocus && lastFocus.visible && lastFocus.enabled) lastFocus.forceActiveFocus() })

    // a build that starts shows itself; a build with nowhere to go shows where to choose it
    readonly property bool building: app.building
    onBuildingChanged: if (building) page = "builds"
    Connections {
        target: app
        function onDestWanted() { win.page = "game"; gamePage.tab = "dest" }
        function onBuildEnded(ok, name) { extras.ended(ok, name) }
    }
    onVisibleChanged: if (visible && !app.setupDone && missingFiles) Qt.callLater(extras.openWizard)  // a first start: the files a build needs, step by step
                      else if (visible && app.news.length > 0) Qt.callLater(extras.openNews)  // after an update: what's new, once

    function tr(s) { const t = app.strings[s]; return t ? t : s }
    function statusTone(st) { return st === "Complete" || st === "Plays" ? "ok" : st === "Limited" ? "warn" : "idle" }
    function stTr(st) { return tr(st) }
    readonly property var pages_: [
        { id: "games", label: tr("Your games"), glyph: "▦" },
        { id: "game", label: app.hasGame ? app.gameName : tr("Build a game"), glyph: "+" },
        { id: "builds", label: tr("Builds"), glyph: "▶" },
        { id: "compat", label: tr("Compatibility"), glyph: "✓" },
        { id: "settings", label: tr("Settings"), glyph: "≡" },
        { id: "help", label: tr("Help"), glyph: "?" }
    ]
    readonly property string pageTitle: (pages_.find(p => p.id === page) || pages_[0]).label

    // ---------------------------------------------------------------- pieces
    // what makes a control pressable: the mouse, Tab focus, Return and Space, a ring when it has focus, a name for screen readers, and a click
    component Hit: MouseArea {
        id: h
        property string name
        property string description
        property real ringRadius: 10
        property int role: Accessible.Button
        property bool checked: false
        property string sound: "select"
        signal activated
        function press() { if (h.sound) app.playSound(h.sound); h.activated() }
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        activeFocusOnTab: enabled
        onClicked: h.press()
        onActiveFocusChanged: if (activeFocus) app.playSound("move")
        Keys.onReturnPressed: h.press()
        Keys.onEnterPressed: h.press()
        Keys.onSpacePressed: h.press()
        Accessible.role: h.role
        Accessible.name: h.name
        Accessible.description: h.description
        Accessible.focusable: true
        Accessible.checkable: h.role === Accessible.RadioButton || h.role === Accessible.PageTab || h.role === Accessible.CheckBox
        Accessible.checked: h.checked
        Accessible.onPressAction: h.press()
        Ring { anchors.margins: -4; radius: h.ringRadius + 4; visible: h.activeFocus }
    }

    // the ring of colour round what's chosen: cyan into violet into pink
    component Ring: Item {
        id: ringItem
        property real radius: 0
        anchors.fill: parent
        Loader {
            anchors.fill: parent
            active: ringItem.visible && !win.lite
            sourceComponent: ringFace
        }
        Rectangle {
            anchors.fill: parent
            visible: win.lite
            radius: ringItem.radius
            color: "transparent"
            border.width: 3
            border.color: pal.ring2
        }
    }
    Component {
        id: ringFace
        Item {
        anchors.fill: parent
        readonly property real radius: parent && parent.parent ? parent.parent.radius : 0
        Rectangle {
            id: grad
            anchors.fill: parent
            radius: parent.radius
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: pal.ring1 }
                GradientStop { position: 0.5; color: pal.ring2 }
                GradientStop { position: 1; color: pal.ring3 }
            }
        }
        Rectangle {
            id: edge
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: 3
            border.color: "white"
        }
        ShaderEffectSource { id: gradTex; anchors.fill: parent; sourceItem: grad; hideSource: true; live: true; visible: false }
        ShaderEffectSource { id: edgeTex; anchors.fill: parent; sourceItem: edge; hideSource: true; live: true; visible: false }
        MultiEffect { anchors.fill: parent; source: gradTex; maskEnabled: true; maskSource: edgeTex; maskThresholdMin: 0.5; maskSpreadAtMin: 0.2 }
        }
    }

    component Tip: ToolTip {
        id: tip
        delay: 500
        contentItem: Label { text: tip.text; color: pal.text; font.pixelSize: 13; wrapMode: Text.Wrap }
        background: Rectangle { radius: 12; color: pal.glassStrong; border.color: pal.glassLine }
    }

    // frosted glass: a soft shadow, a white wash and a light rim
    component Glass: Item {
        id: gl
        property real radius: 24
        property bool strong: false
        property bool shadow: true
        Rectangle {
            id: gshape
            anchors.fill: parent
            radius: gl.radius
            color: gl.strong ? pal.glassStrong : pal.glass
            border.color: pal.glassLine
            border.width: 1.5
        }
        MultiEffect {
            source: gshape; anchors.fill: gshape
            visible: gl.shadow && !win.lite
            shadowEnabled: true; shadowColor: pal.shadow; shadowBlur: 0.8; shadowVerticalOffset: 4; blurMax: 24
            z: -1
        }
    }

    // a button: a pill of glass. primary (filled), secondary, danger, ghost (text only) or chip (a choice among several; `selected` rings it)
    component Btn: Item {
        id: b
        property string text
        property string tone: "secondary"
        property bool selected: false
        property bool compact: false
        property string accessibleName: text
        property string tip
        property int role: Accessible.Button
        property string sound: tone === "danger" ? "back" : "select"
        readonly property bool hasFocus: hit.activeFocus
        function focusIn() { hit.forceActiveFocus() }
        signal clicked
        objectName: "pill"  // test_window.py checks every button has a name
        readonly property bool filled: tone === "primary"
        implicitWidth: Math.max(compact ? 56 : 88, lab.implicitWidth + (compact ? 26 : 36))
        implicitHeight: compact ? 34 : 44
        opacity: enabled || win.blocked ? 1 : 0.45
        scale: hit.pressed ? 0.96 : hit.containsMouse && enabled ? 1.03 : 1
        Behavior on scale { NumberAnimation { duration: 90 } }
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            visible: b.tone !== "ghost" || hit.containsMouse
            gradient: b.filled ? fillGrad : null
            Gradient {
                id: fillGrad
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: pal.ring1 }
                GradientStop { position: 1; color: pal.ring2 }
            }
            color: b.tone === "danger" ? pal.dangerBg : b.tone === "ghost" ? pal.hover
                 : b.tone === "chip" && b.selected ? pal.glassStrong : hit.containsMouse ? pal.glassStrong : pal.glass
            border.color: b.filled || b.tone === "danger" ? "transparent" : pal.glassLine
            border.width: 1.5
        }
        Ring { radius: height / 2; visible: b.tone === "chip" && b.selected }
        Label {
            id: lab
            anchors.centerIn: parent
            width: Math.min(implicitWidth, b.width - 14)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: b.text
            color: b.filled ? "#ffffff" : b.tone === "danger" ? pal.dangerFg : b.tone === "ghost" ? pal.accentText : pal.text
            font.family: T.display
            font.pixelSize: b.compact ? 14 : 16
            font.weight: Font.Bold
        }
        Hit { id: hit; name: b.accessibleName; description: b.tip; role: b.role; checked: b.selected; sound: b.sound; ringRadius: b.height / 2; onActivated: b.clicked() }
        Tip { visible: hit.containsMouse && b.tip.length > 0; text: b.tip }
    }

    // a game's star in Your games: starred games come first, and have a filter of their own
    component Star: Rectangle {
        id: star
        property string path
        readonly property bool on: isFavorite(path)
        width: 30; height: 30; radius: 15
        color: Qt.rgba(1, 1, 1, on ? 0.92 : 0.6)
        Label { anchors.centerIn: parent; text: star.on ? "★" : "☆"; color: star.on ? "#f2b705" : "#56636f"; font.pixelSize: 17 }
        Hit { name: star.on ? tr("Remove from favourites") : tr("Add to favourites"); ringRadius: 15; onActivated: app.toggleFavorite(star.path) }
    }

    // an on/off switch
    component Toggle: Item {
        id: tg
        property bool on: false
        property string accessibleName
        signal toggled(bool on)
        implicitWidth: 54; implicitHeight: 30
        Rectangle {
            anchors.fill: parent; radius: height / 2
            gradient: tg.on ? onGrad : null
            Gradient { id: onGrad; orientation: Gradient.Horizontal; GradientStop { position: 0; color: pal.ring1 } GradientStop { position: 1; color: pal.ring2 } }
            color: pal.track
            Rectangle {
                width: 24; height: 24; radius: 12; y: 3
                x: tg.on ? parent.width - width - 3 : 3
                color: "#ffffff"
                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutBack } }
            }
        }
        Hit { name: tg.accessibleName; role: Accessible.CheckBox; checked: tg.on; ringRadius: 15; onActivated: tg.toggled(!tg.on) }
    }

    // a status badge: ok (green), warn (amber), idle (grey), bad (red), info (the accent)
    component Badge: Rectangle {
        id: bd
        property string text
        property string tone: "idle"
        implicitWidth: bl.implicitWidth + 18
        implicitHeight: 24
        radius: 12
        color: tone === "ok" ? pal.okBg : tone === "warn" ? pal.warnBg : tone === "bad" ? pal.dangerBg : tone === "info" ? pal.navActive : pal.idleBg
        Label {
            id: bl
            anchors.centerIn: parent
            text: bd.text
            font.pixelSize: 12; font.weight: Font.Bold
            color: bd.tone === "ok" ? pal.okFg : bd.tone === "warn" ? pal.warnFg : bd.tone === "bad" ? pal.dangerFg : bd.tone === "info" ? pal.accentText : pal.idleFg
        }
    }

    // a picture with rounded corners, or the game's name on a colour when there's none
    component RoundImage: Item {
        id: ri
        property string source
        property real radius: 16
        property string fallback
        Rectangle {
            anchors.fill: parent; radius: ri.radius
            visible: img.status !== Image.Ready
            gradient: Gradient {
                GradientStop { position: 0; color: pal.ring1 }
                GradientStop { position: 1; color: pal.ring2 }
            }
            Label {
                anchors.fill: parent; anchors.margins: 10
                text: ri.fallback; color: "#ffffff"
                font.family: T.display; font.pixelSize: Math.max(11, ri.height / 10); font.weight: Font.Bold
                wrapMode: Text.WordWrap; verticalAlignment: Text.AlignBottom; elide: Text.ElideRight
            }
        }
        Image {
            id: img
            anchors.fill: parent
            source: ri.source
            fillMode: Image.PreserveAspectCrop; smooth: true; mipmap: true; asynchronous: true
            // a picture that can't be read is said in window.log (gui.start_logging), with the start of its address
            onStatusChanged: if (status === Image.Error) console.warn("picture could not be shown: " + String(source).slice(0, 80))
        }
        // The rounded corners: the picture and a rounded shape, each through a ShaderEffectSource that hides it and is redrawn as it changes.
        // Hidden layered items (visible: false) were used before, and the pictures went blank after a while on a tester's PC (2026-11-30).
        Rectangle { id: mask; anchors.fill: parent; radius: ri.radius; color: "white" }
        ShaderEffectSource { id: imgTex; anchors.fill: parent; sourceItem: img; hideSource: !win.lite; live: true; visible: false }
        ShaderEffectSource { id: maskTex; anchors.fill: parent; sourceItem: mask; hideSource: true; live: true; visible: false }
        MultiEffect { anchors.fill: parent; source: imgTex; maskEnabled: true; maskSource: maskTex; maskThresholdMin: 0.5; maskSpreadAtMin: 0.2; visible: !win.lite && img.status === Image.Ready }
    }

    // a page: a scrolling column, centred and at most 1160 wide
    component Page: Flickable {
        id: pg
        default property alias content: col.data
        property alias spacing: col.spacing
        contentHeight: col.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: pg.contentHeight > pg.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        ColumnLayout {
            id: col
            width: Math.min(1160, pg.width - (win.narrow ? 40 : 80))
            x: (pg.width - width) / 2
            y: 14
            spacing: 18
        }
    }

    // a page's title and what it's for, with buttons on the right
    component Header: Item {
        id: hd
        property string title
        property string sub
        default property alias actions: act.data
        Layout.fillWidth: true
        implicitHeight: Math.max(tcol.implicitHeight, act.implicitHeight)
        ColumnLayout {
            id: tcol
            anchors.left: parent.left; anchors.right: act.left; anchors.rightMargin: 16
            spacing: 2
            Label { text: hd.title; visible: false; color: pal.text; font.family: T.display; font.pixelSize: 30; font.weight: Font.Bold; Layout.fillWidth: true; elide: Text.ElideRight }
            Label { text: hd.sub; visible: text.length > 0; color: pal.muted; font.pixelSize: 14; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        }
        Row { id: act; anchors.right: parent.right; anchors.bottom: parent.bottom; spacing: 8 }
    }

    // a panel: a card of frosted glass with a title
    component Panel: Item {
        id: pn
        property string title
        property string sub
        property real padding: 22
        default property alias content: pc.data
        Layout.fillWidth: true
        implicitHeight: pc.implicitHeight + 2 * padding
        Glass { anchors.fill: parent; radius: 26 }
        ColumnLayout {
            id: pc
            x: pn.padding; y: pn.padding
            width: pn.width - 2 * pn.padding
            spacing: 10
            Label { visible: pn.title.length > 0; text: pn.title; color: pal.text; font.family: T.display; font.pixelSize: 20; font.weight: Font.Bold; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            Label { visible: pn.sub.length > 0; text: pn.sub; color: pal.muted; font.pixelSize: 13; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        }
    }

    // the logs of a game that went wrong, where a player looks for them (Builds, Help); the Wii U's address is set in Settings
    component LogsPanel: Panel {
        title: tr("Does a game stop or freeze on your Wii U?")
        sub: tr("Get its logs here, and the Builder says what went wrong. The ftpiiu plugin must be on.")
        Row {
            spacing: 10
            Btn {
                compact: true; text: app.wiiuAddress ? tr("Get logs") : tr("Settings")
                accessibleName: app.wiiuAddress ? tr("Fetch the games' logs and crash reports from the Wii U") : tr("Set the Wii U's address in Settings")
                onClicked: app.wiiuAddress ? app.fetchWiiuLogs() : win.page = "settings"
            }
            Label { visible: !app.wiiuAddress; anchors.verticalCenter: parent.verticalCenter; text: tr("Set the Wii U's address in Settings"); color: pal.muted; font.pixelSize: 13 }
        }
        Label { visible: app.wiiuAddress && app.wiiuState.length > 0; Layout.fillWidth: true; text: tr(app.wiiuState); color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap }
    }

    // a line in a panel: a dot, what it is, what's chosen, and buttons on the right
    component SRow: Item {
        id: sr
        property string title
        property string sub
        property string dot: ""  // "", ok, bad or idle
        property bool line: true
        property bool mono: false
        default property alias trailing: trail.data
        Layout.fillWidth: true
        implicitHeight: Math.max(56, tcol.implicitHeight + 20, trail.implicitHeight + 14)
        Rectangle { visible: sr.line; width: parent.width; height: 1; color: pal.line }
        Rectangle {
            id: dotMark
            visible: sr.dot.length > 0
            width: 12; height: 12; radius: 6
            anchors.verticalCenter: parent.verticalCenter
            color: sr.dot === "ok" ? pal.okDot : sr.dot === "bad" ? pal.red : pal.track
            border.color: "#ffffff"; border.width: 2
        }
        ColumnLayout {
            id: tcol
            anchors.left: parent.left; anchors.leftMargin: sr.dot.length > 0 ? 24 : 0
            anchors.right: trail.left; anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 1
            Label { text: sr.title; color: pal.text; font.family: T.display; font.pixelSize: 15; font.weight: Font.Bold; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            Label {
                text: sr.sub; visible: text.length > 0; color: pal.muted
                font.pixelSize: 13; font.family: sr.mono ? T.mono : T.font
                Layout.fillWidth: true; wrapMode: Text.Wrap
            }
        }
        Row { id: trail; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 8 }
    }

    component Bar: Rectangle {
        property real value: 0
        implicitHeight: 14
        radius: 7
        color: pal.track
        Rectangle {
            width: Math.max(height, parent.width * Math.max(0, Math.min(1, parent.value))); height: parent.height; radius: parent.radius
            visible: parent.value > 0
            gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: pal.ring1 } GradientStop { position: 1; color: pal.ring2 } }
        }
    }

    component LogPanel: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 240
        radius: 18
        color: pal.logBg
        ScrollView {
            anchors.fill: parent
            anchors.margins: 12
            TextArea {
                readOnly: true
                text: app.log
                color: pal.logText
                font.family: T.mono
                font.pixelSize: 12
                wrapMode: TextEdit.NoWrap
                background: null
                selectByMouse: true
                onTextChanged: cursorPosition = length
            }
        }
    }

    // a newer release, from its offer to its being ready (gui.py's updater part)
    component UpdateCard: Panel {
        id: uc
        readonly property string st: app.updateState
        visible: ["available", "downloading", "unpacking", "ready", "restarting", "failed"].indexOf(st) >= 0
        title: st === "failed" ? tr("The update stopped") : tr("An update is out") + (app.updateTitle ? ": " + app.updateTitle : "")
        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: uc.st === "available" ? app.updateNotes
                : uc.st === "downloading" ? tr("Downloading...") + " " + app.updateProgress + "%"
                : uc.st === "unpacking" ? tr("Unpacking...")
                : uc.st === "ready" ? tr("Ready. It opens the next time you start the Builder.")
                : app.updateMessage
            textFormat: Text.PlainText  // release notes are Markdown from GitHub: shown as text, so no picture is fetched
            color: pal.muted; font.pixelSize: 13; wrapMode: Text.WordWrap
            maximumLineCount: uc.st === "available" ? 3 : 8
            elide: Text.ElideRight
        }
        Bar { Layout.fillWidth: true; value: app.updateProgress / 100; visible: uc.st === "downloading" || uc.st === "unpacking" }
        Row {
            spacing: 8
            visible: uc.st !== "unpacking" && uc.st !== "restarting"
            Btn { text: tr("Update"); accessibleName: "Download the update"; tone: "primary"; visible: uc.st === "available"; onClicked: app.startUpdate() }
            Btn { text: tr("Restart now"); accessibleName: "Restart into the new version"; tone: "primary"; visible: uc.st === "ready"; enabled: !app.building; onClicked: app.restartForUpdate() }
            Btn { text: tr("Try again"); accessibleName: "Try the update again"; tone: "primary"; visible: uc.st === "failed"; onClicked: app.startUpdate() }
            Btn { text: tr("Cancel"); accessibleName: "Cancel the download"; tone: "danger"; visible: uc.st === "downloading"; onClicked: app.cancelUpdate() }
            Btn { text: tr("Later"); accessibleName: "Update later"; visible: uc.st !== "downloading"; onClicked: app.laterUpdate() }
        }
    }

    // a key on the keyboard, drawn as a round cap, beside what it does
    component KeyHint: Row {
        property string key
        property string label
        spacing: 6
        Rectangle {
            width: Math.max(26, kl.implicitWidth + 12); height: 26; radius: 13
            color: "transparent"; border.color: pal.text; border.width: 2
            anchors.verticalCenter: parent.verticalCenter
            Label { id: kl; anchors.centerIn: parent; text: parent.parent.key; color: pal.text; font.pixelSize: 11; font.weight: Font.Bold }
        }
        Label { text: parent.label; color: pal.text; font.family: T.display; font.pixelSize: 16; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
    }

    // ---------------------------------------------------------------- behind everything: soft colour, slowly drifting, and the open game's art
    Item {
        id: backdrop
        anchors.fill: parent
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: pal.bgTop }
                GradientStop { position: 1; color: pal.bgBottom }
            }
        }
        Image {
            anchors.fill: parent
            source: app.hasGame ? (app.tileUrl || app.icon) : ""
            fillMode: Image.PreserveAspectCrop
            opacity: 0.22
            visible: false
            id: backArt
        }
        MultiEffect { anchors.fill: parent; source: backArt; blurEnabled: true; blur: 1; blurMax: 64; opacity: 0.35; visible: !win.lite && app.hasGame && backArt.status === Image.Ready }
        Repeater {
            model: [
                { c: pal.bubble1, s: 520, x: 0.08, y: 0.18, dx: 60, dy: 40, t: 21000 },
                { c: pal.bubble2, s: 440, x: 0.78, y: 0.12, dx: -50, dy: 60, t: 26000 },
                { c: pal.bubble3, s: 380, x: 0.62, y: 0.78, dx: 70, dy: -40, t: 23000 },
                { c: pal.bubble1, s: 300, x: 0.28, y: 0.86, dx: -40, dy: -50, t: 29000 }
            ].filter(() => !win.lite)
            Rectangle {
                required property var modelData
                width: modelData.s; height: width; radius: width / 2
                color: modelData.c
                opacity: 0.45
                x: win.width * modelData.x - width / 2
                y: win.height * modelData.y - height / 2
                layer.enabled: true
                layer.effect: MultiEffect { blurEnabled: true; blur: 1; blurMax: 64 }
                transform: Translate {
                    id: drift
                    SequentialAnimation on x {
                        loops: Animation.Infinite; running: true
                        NumberAnimation { to: modelData.dx; duration: modelData.t; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 0; duration: modelData.t; easing.type: Easing.InOutSine }
                    }
                    SequentialAnimation on y {
                        loops: Animation.Infinite; running: true
                        NumberAnimation { to: modelData.dy; duration: modelData.t * 1.3; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 0; duration: modelData.t * 1.3; easing.type: Easing.InOutSine }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- the window
    Item {
        id: pages
        objectName: "pages"  // test_window.py checks it is out of reach under a question
        anchors.fill: parent
        enabled: !win.blocked

        // ---- the bar on top: the builder, the page, whether its files are there, and the time
        Item {
            id: topBar
            width: parent.width
            height: 96
            // left: the logo and how many games
            Item {
                x: 18; y: 18
                width: logoRow.implicitWidth + 30; height: 60
                Glass { anchors.fill: parent; radius: 30; strong: true }
                Row {
                    id: logoRow
                    anchors.centerIn: parent
                    spacing: 10
                    Image { source: appIcon; width: 44; height: 44; fillMode: Image.PreserveAspectFit; smooth: true; mipmap: true; Accessible.ignored: true; anchors.verticalCenter: parent.verticalCenter }
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !win.narrow
                        Label { text: "3D"; color: pal.red; font.family: T.display; font.pixelSize: 22; font.weight: Font.Black }
                        Label { text: "ii U"; color: pal.accentText; font.family: T.display; font.pixelSize: 22; font.weight: Font.Black }
                    }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: countLabel.implicitWidth + 18; height: 28; radius: 14
                        color: pal.navActive
                        Label { id: countLabel; anchors.centerIn: parent; text: win.library.length + " " + (win.library.length === 1 ? tr("game") : tr("games")); color: pal.accentText; font.pixelSize: 13; font.weight: Font.Bold }
                    }
                }
            }
            // middle: the page
            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 14
                width: Math.min(560, parent.width - 2 * 330); height: 68
                Glass { anchors.fill: parent; radius: 34; strong: true }
                Label {
                    anchors.centerIn: parent
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: win.pageTitle
                    color: pal.text; font.family: T.display; font.pixelSize: 30; font.weight: Font.Black
                }
            }
            // right: the files, and the time
            Item {
                anchors.right: parent.right; anchors.rightMargin: 18; y: 18
                width: clockRow.implicitWidth + 34; height: 60
                Glass { anchors.fill: parent; radius: 30; strong: true }
                Row {
                    id: clockRow
                    anchors.centerIn: parent
                    spacing: 12
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 34; height: 34; radius: 17
                        color: win.missingFiles ? pal.dangerBg : pal.okBg
                        Label { anchors.centerIn: parent; text: win.missingFiles ? "!" : "✓"; color: win.missingFiles ? pal.dangerFg : pal.okFg; font.pixelSize: 17; font.weight: Font.Black }
                        Hit { name: win.missingFiles ? tr("Files missing") : tr("Ready to build"); description: tr("Manage your files"); ringRadius: 17; onActivated: win.page = "settings" }
                        Tip { visible: parent.children[1].containsMouse; text: win.missingFiles ? tr("Some files are missing. Settings shows which.") : tr("Ready to build") }
                    }
                    Label {
                        id: clock
                        anchors.verticalCenter: parent.verticalCenter
                        color: pal.text; font.family: T.display; font.pixelSize: 24; font.weight: Font.Black
                        function now() { const d = new Date(); return Qt.formatTime(d, "HH:mm") + "  |  " + Qt.formatDate(d, "dd/MM") }
                        text: now()
                        Timer { interval: 5000; running: true; repeat: true; onTriggered: clock.text = clock.now() }
                    }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: app.building
                        width: 34; height: 34; radius: 17
                        gradient: Gradient { GradientStop { position: 0; color: pal.ring1 } GradientStop { position: 1; color: pal.ring2 } }
                        Label { anchors.centerIn: parent; text: Math.round(app.progress * 100); color: "#ffffff"; font.pixelSize: 12; font.weight: Font.Black }
                    }
                }
            }
        }

        // ---- the dock at the bottom: the pages, with what the keys do on either side
        Item {
            id: dock
            width: parent.width
            height: 104
            anchors.bottom: parent.bottom
            Item {
                x: 18; anchors.verticalCenter: parent.verticalCenter
                visible: !win.narrow
                width: hintsL.implicitWidth + 32; height: 70
                Glass { anchors.fill: parent; radius: 22; strong: true }
                Column { id: hintsL; anchors.centerIn: parent; spacing: 6; KeyHint { key: "↵"; label: tr("Select") } KeyHint { key: "Tab"; label: tr("Move") } }
            }
            Row {
                anchors.centerIn: parent
                spacing: 8
                Repeater {
                    model: win.pages_
                    Item {
                        id: tileItem
                        required property var modelData
                        readonly property bool current: win.page === modelData.id
                        width: 100; height: 74
                        y: current ? -6 : 0
                        Behavior on y { NumberAnimation { duration: 140; easing.type: Easing.OutBack } }
                        Glass { anchors.fill: parent; radius: 20; strong: tileItem.current }
                        Ring { radius: 20; visible: tileItem.current }
                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 8; height: 36; verticalAlignment: Text.AlignVCenter
                            text: modelData.glyph
                            color: tileItem.current ? pal.accentText : pal.muted
                            font.pixelSize: 25; font.weight: Font.Black
                        }
                        Label {  // the page's name; the open game's can be long
                            x: 6; y: 47; width: parent.width - 12
                            horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; maximumLineCount: 1
                            text: modelData.label
                            color: tileItem.current ? pal.accentText : pal.text
                            font.pixelSize: 12; font.weight: Font.DemiBold
                        }
                        Rectangle {
                            visible: modelData.id === "builds" && (app.building || app.queuePending > 0)
                            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: -4
                            width: Math.max(22, cl.implicitWidth + 12); height: 22; radius: 11
                            gradient: Gradient { GradientStop { position: 0; color: pal.ring2 } GradientStop { position: 1; color: pal.ring3 } }
                            Label { id: cl; anchors.centerIn: parent; text: app.building ? "●" + (app.queuePending ? " +" + app.queuePending : "") : app.queuePending; color: "#ffffff"; font.pixelSize: 11; font.weight: Font.Bold }
                        }
                        Hit { id: navHit; name: modelData.label; role: Accessible.PageTab; checked: tileItem.current; ringRadius: 20; sound: ""; onActivated: win.page = modelData.id }
                        Tip { visible: navHit.containsMouse; text: modelData.label }
                    }
                }
            }
            Item {
                anchors.right: parent.right; anchors.rightMargin: 18; anchors.verticalCenter: parent.verticalCenter
                visible: !win.narrow
                width: hintsR.implicitWidth + 32; height: 70
                Glass { anchors.fill: parent; radius: 22; strong: true }
                Column { id: hintsR; anchors.centerIn: parent; spacing: 6; KeyHint { key: "^O"; label: tr("Add game") } KeyHint { key: "F1"; label: tr("Help") } }
            }
        }

        Item {
            id: content
            anchors.top: topBar.bottom
            anchors.bottom: dock.top
            anchors.left: parent.left
            anchors.right: parent.right

            // ---------------- your games
            Page {
                id: gamesPage
                anchors.fill: parent
                visible: win.page === "games"
                property string query: ""
                property bool listMode: app.libraryList
                // only the first games are drawn, and more as the page is scrolled down: hundreds at once held the window up (issue #172)
                readonly property int step: 60
                property int limit: step
                onQueryChanged: limit = step
                onContentYChanged: if (visible && limit < shown.length && contentY + height > contentHeight - 600) limit += step
                readonly property var shown: libraryOrdered(win.library.filter(g => libraryShown(g, app.libraryFilter)
                                                                                 && (!query || g.name.toLowerCase().indexOf(query.toLowerCase()) >= 0)))
                readonly property int stale: win.library.filter(g => !!g.stale).length
                UpdateCard { }
                Label {  // only until there's a game: the Add game button's tip says it after that
                    visible: win.library.length === 0
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: tr("Drop a .3ds, .cci, .cia or .cxi anywhere on this window to add it. Encrypted or decrypted.")
                    color: pal.muted; font.pixelSize: 14
                }
                // search and order on the left, adding games on the right
                Item {
                    Layout.fillWidth: true
                    implicitHeight: 44
                    TextField {
                        id: searchBox
                        width: Math.max(120, Math.min(320, parent.width - sortBox.width - addRow.width - 24)); height: 44
                        placeholderText: tr("Search games")
                        Accessible.name: tr("Search games")
                        color: pal.text; placeholderTextColor: pal.muted
                        font.pixelSize: 15
                        leftPadding: 18
                        background: Rectangle { radius: 22; color: pal.glass; border.color: parent.activeFocus ? pal.ring2 : pal.glassLine; border.width: 1.5 }
                        onTextChanged: gamesPage.query = text
                    }
                    Pick {
                        id: sortBox
                        anchors.left: searchBox.right; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter
                        width: win.narrow ? 170 : 200
                        property var keys: ["added", "name", "status", "built"]
                        model: [tr("Recently added"), tr("Name"), tr("Wii U status"), tr("Last built")]
                        currentIndex: Math.max(0, keys.indexOf(app.librarySort))
                        Accessible.name: tr("Sort")
                        onActivated: index => app.setLibrarySort(keys[index])
                    }
                    Row {
                        id: addRow
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        Btn { text: app.scanning ? tr("Scanning...") : tr("Scan a folder"); enabled: !win.busy && !app.scanning; onClicked: app.scanFolder() }
                        Btn {
                            text: "+ " + tr("Add game"); accessibleName: tr("Add game"); tone: "primary"; enabled: !win.busy
                            tip: tr("Drop a .3ds, .cci, .cia or .cxi anywhere on this window to add it. Encrypted or decrypted.")
                            onClicked: { app.chooseGame(); if (app.hasGame) win.page = "game" }
                        }
                        Btn { compact: true; anchors.verticalCenter: parent.verticalCenter; text: "▦"; tone: "chip"; selected: !gamesPage.listMode; accessibleName: tr("Show as tiles"); onClicked: app.setLibraryList(false) }
                        Btn { compact: true; anchors.verticalCenter: parent.verticalCenter; text: "☰"; tone: "chip"; selected: gamesPage.listMode; accessibleName: tr("Show as a list"); onClicked: app.setLibraryList(true) }
                    }
                }
                // the filter's chips, and what outdated games need. The Flow has a width of its own: inside a RowLayout it sizes itself forever (the window stood still)
                Item {
                    Layout.fillWidth: true
                    implicitHeight: Math.max(chipFlow.implicitHeight, outdatedRow.height)
                    Flow {
                        id: chipFlow
                        width: parent.width - (outdatedRow.width > 0 ? outdatedRow.width + 12 : 0)
                        spacing: 6
                        Repeater {
                            model: [{ id: "all", label: tr("All") }, { id: "favorites", label: "★ " + tr("Favourites") }, { id: "plays", label: tr("Playable") },
                                    { id: "built", label: tr("Built") }, { id: "notbuilt", label: tr("Not built") }, { id: "outdated", label: tr("Outdated") }]
                            Btn {
                                required property var modelData
                                compact: true; tone: "chip"; role: Accessible.RadioButton
                                text: modelData.label + "  " + win.library.filter(g => libraryShown(g, modelData.id)).length
                                accessibleName: modelData.label
                                selected: app.libraryFilter === modelData.id
                                onClicked: app.setLibraryFilter(modelData.id)
                            }
                        }
                    }
                    Row {
                        id: outdatedRow
                        anchors.right: parent.right
                        spacing: 6
                        Btn { visible: app.gameNews.length > 0; compact: true; text: tr("What's new"); accessibleName: tr("What's new for your games"); tip: tr("What's new for your games"); onClicked: extras.openGameNews() }
                        Btn {
                            visible: gamesPage.stale > 0
                            compact: true; tone: "primary"
                            text: "⟳ " + tr("Rebuild outdated") + " (" + gamesPage.stale + ")"
                            accessibleName: tr("Rebuild outdated")
                            tip: tr("Builds every game made with an older Builder again, with its own options, one after the other")
                            enabled: !win.busy && !win.missingFiles
                            onClicked: if (app.queueOutdated() > 0) win.page = "builds"
                        }
                    }
                }
                // the list: a big row of glass a game, the one under the mouse ringed
                ColumnLayout {
                    visible: gamesPage.listMode
                    Layout.fillWidth: true
                    spacing: 10
                    Repeater {
                        model: gamesPage.listMode ? gamesPage.shown : []
                        Loader {
                        id: rowHost
                        required property var modelData
                        required property int index
                        active: index < gamesPage.limit
                        visible: active
                        Layout.fillWidth: true
                        sourceComponent: Item {
                            id: row
                            readonly property var modelData: rowHost.modelData
                            implicitHeight: Math.max(84, rowMid.implicitHeight + 24)
                            HoverHandler { id: rowHover }
                            Glass { anchors.fill: parent; radius: 22; strong: rowHover.hovered || row.modelData.current }
                            Ring { radius: 22; visible: rowHover.hovered || row.modelData.current }
                            RoundImage {
                                x: 12; anchors.verticalCenter: parent.verticalCenter; width: 60; height: 60; radius: 14
                                source: row.modelData.cover || row.modelData.icon
                                fallback: row.modelData.name
                            }
                            Star { x: 4; y: 4; path: row.modelData.path }
                            ColumnLayout {
                                id: rowMid
                                x: 88; anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 88 - rowRight.width - 30
                                spacing: 4
                                Label { text: row.modelData.name; color: pal.text; font.family: T.display; font.pixelSize: 20; font.weight: Font.Black; elide: Text.ElideRight; Layout.fillWidth: true }
                                Flow {
                                    Layout.fillWidth: true; spacing: 6
                                    Badge { text: "Wii U: " + stTr(row.modelData.status); tone: statusTone(row.modelData.status) }
                                    Badge { text: "Cemu: " + stTr(row.modelData.cemu || "Untested"); tone: statusTone(row.modelData.cemu || "Untested") }
                                    Badge { visible: !!row.modelData.stale; text: tr("Newer Builder: build again for its fixes"); tone: "info" }
                                }
                            }
                            Column {
                                id: rowRight
                                anchors.right: parent.right; anchors.rightMargin: 22; anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(360, parent.width * 0.34)
                                spacing: 4
                                Row {
                                    anchors.right: parent.right
                                    spacing: 8
                                    Label {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: !row.modelData.lastWhen ? tr("Never built") : (row.modelData.lastOk ? tr("Built") : tr("Build failed")) + " " + row.modelData.lastWhen
                                        color: row.modelData.lastWhen && !row.modelData.lastOk ? pal.dangerFg : pal.text
                                        font.family: T.display; font.pixelSize: 13; font.weight: Font.Bold
                                    }
                                    Label { anchors.verticalCenter: parent.verticalCenter; text: row.modelData.lastOk ? "♛" : "◇"; color: row.modelData.lastOk ? "#e8b923" : pal.muted; font.pixelSize: 16 }
                                }
                                Row {
                                    anchors.right: parent.right
                                    spacing: 6
                                    Btn { compact: true; text: tr("Options"); accessibleName: tr("Options") + ": " + row.modelData.name; enabled: !win.busy; onClicked: { win.page = "game"; Qt.callLater(app.openRecent, row.modelData.path) } }
                                    Btn { compact: true; tone: "primary"; text: !!row.modelData.built ? tr("Rebuild") : tr("Build"); accessibleName: (!!row.modelData.built ? tr("Rebuild") : tr("Build")) + ": " + row.modelData.name; enabled: !win.busy && !win.missingFiles; onClicked: app.rebuildGame(row.modelData.path) }
                                    Btn { compact: true; tone: "danger"; text: "✕"; implicitWidth: 34; accessibleName: tr("Remove from Your games") + ": " + row.modelData.name; enabled: !win.busy; onClicked: app.forgetGame(row.modelData.path) }
                                }
                            }
                        }
                        }
                    }
                    Label { visible: gamesPage.shown.length === 0; text: tr("Add a game"); color: pal.muted; font.pixelSize: 15 }
                }
                Flow {
                    id: grid
                    visible: !gamesPage.listMode
                    Layout.fillWidth: true
                    spacing: 16
                    readonly property int cols: Math.max(2, Math.floor((width + spacing) / (196 + spacing)))
                    readonly property real tileW: (width - (cols - 1) * spacing) / cols
                    Repeater {
                        model: gamesPage.listMode ? [] : gamesPage.shown
                        Loader {
                        id: tileHost
                        required property var modelData
                        required property int index
                        active: index < gamesPage.limit
                        visible: active
                        sourceComponent: Rectangle {
                            id: tile
                            readonly property var modelData: tileHost.modelData
                            width: grid.tileW
                            height: tileCol.implicitHeight + tileW() + 24
                            function tileW() { return grid.tileW - 20 }
                            radius: 26
                            color: "transparent"
                            HoverHandler { id: tileHover }
                            Glass { anchors.fill: parent; radius: 26; strong: tileHover.hovered || modelData.current }
                            Ring { radius: 26; visible: tileHover.hovered || modelData.current }
                            RoundImage {
                                x: 10; y: 10; width: tile.tileW(); height: width
                                radius: 12
                                source: modelData.cover || modelData.icon
                                fallback: modelData.name
                                Hit { enabled: !win.busy; name: tr("Open") + " " + modelData.name; ringRadius: 12; onActivated: { win.page = "game"; Qt.callLater(app.openRecent, modelData.path) } }
                            }
                            Star { x: 16; y: 16; path: modelData.path }
                            Btn {
                                x: tile.width - width - 16; y: 16
                                compact: true; tone: "danger"
                                text: "✕"; accessibleName: tr("Remove from Your games") + ": " + modelData.name
                                opacity: (tileHover.hovered || hasFocus) && !win.busy ? 1 : 0
                                enabled: !win.busy
                                implicitWidth: 32
                                onClicked: app.forgetGame(modelData.path)
                            }
                            ColumnLayout {
                                id: tileCol
                                x: 12; y: tile.tileW() + 18; width: tile.width - 24
                                spacing: 6
                                Label { text: modelData.name; color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
                                Flow {
                                    Layout.fillWidth: true; spacing: 6
                                    Badge { text: "Wii U: " + stTr(modelData.status); tone: statusTone(modelData.status) }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: !modelData.lastWhen ? tr("Never built") : (modelData.lastOk ? tr("Built") : tr("Build failed")) + " " + modelData.lastWhen
                                    color: modelData.lastWhen && !modelData.lastOk ? pal.dangerFg : pal.muted; font.pixelSize: 12; elide: Text.ElideRight
                                }
                                Label {
                                    visible: !!modelData.stale
                                    Layout.fillWidth: true
                                    text: tr("Newer Builder: build again for its fixes")
                                    color: pal.accentText; font.pixelSize: 12; font.weight: Font.DemiBold; wrapMode: Text.WordWrap
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    Btn { Layout.fillWidth: true; Layout.preferredWidth: 1; compact: true; text: tr("Options"); accessibleName: tr("Options") + ": " + modelData.name; enabled: !win.busy; onClicked: { win.page = "game"; Qt.callLater(app.openRecent, modelData.path) } }
                                    Btn { Layout.fillWidth: true; Layout.preferredWidth: 1; compact: true; tone: "primary"; text: !!modelData.built ? tr("Rebuild") : tr("Build"); accessibleName: (modelData.built ? tr("Rebuild") : tr("Build")) + ": " + modelData.name; enabled: !win.busy && !win.missingFiles; onClicked: app.rebuildGame(modelData.path) }
                                }
                            }
                        }
                        }
                    }
                    Rectangle {
                        width: grid.tileW; height: Math.max(200, grid.tileW + 110)
                        radius: 16; color: "transparent"
                        border.color: pal.track; border.width: 2
                        ColumnLayout {
                            anchors.centerIn: parent; spacing: 4
                            Label { text: "+"; color: pal.accentText; font.pixelSize: 40; Layout.alignment: Qt.AlignHCenter }
                            Label { text: tr("Add a game"); color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold; Layout.alignment: Qt.AlignHCenter }
                            Label { text: tr("or drop its file here"); color: pal.muted; font.pixelSize: 12; Layout.alignment: Qt.AlignHCenter }
                        }
                        Hit { enabled: !win.busy; name: tr("Add a game"); ringRadius: 16; onActivated: { app.chooseGame(); if (app.hasGame) win.page = "game" } }
                    }
                }
            }

            // ---------------- the open game: its extras, saves, look and sound, where it goes, and the build
            Page {
                id: gamePage
                anchors.fill: parent
                visible: win.page === "game"
                property string tab: "extras"
                Panel {
                    visible: !app.hasGame
                    title: tr("No game open")
                    sub: tr("Pick one of your 3DS games: a .3ds, .cci, .cia or .cxi dump, encrypted or decrypted. Ctrl+O works too.")
                    Row {
                        spacing: 8
                        Btn { text: tr("Choose a game"); tone: "primary"; enabled: !win.busy; onClicked: app.chooseGame() }
                        Btn { text: tr("Your games"); onClicked: win.page = "games" }
                    }
                }
                // the game: its art, name, results
                Panel {
                    visible: app.hasGame
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 20
                        RoundImage {
                            Layout.preferredWidth: 132; Layout.preferredHeight: 132
                            Layout.alignment: Qt.AlignTop
                            radius: 14
                            source: app.tileUrl || app.icon
                            fallback: app.gameName
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Label { text: app.gameName; color: pal.text; font.family: T.display; font.pixelSize: 24; font.weight: Font.DemiBold; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                            Label { text: app.meta + (app.maker ? "  ·  " + app.maker : ""); color: pal.muted; font.family: T.mono; font.pixelSize: 12; elide: Text.ElideMiddle; Layout.fillWidth: true }
                            Flow { spacing: 6; Layout.fillWidth: true; Badge { text: tr(app.badge); tone: app.known ? "ok" : "idle" } }
                            Label { text: app.building ? app.detail : app.note; color: pal.muted; font.pixelSize: 13; wrapMode: Text.WordWrap; Layout.fillWidth: true; maximumLineCount: 3; elide: Text.ElideRight }
                        }
                        Btn { Layout.alignment: Qt.AlignTop; text: tr("Change game"); enabled: !win.busy; onClicked: app.chooseGame() }
                    }
                }
                RowLayout {
                    visible: app.hasGame
                    Layout.fillWidth: true
                    spacing: 18
                    // the tabs
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        implicitHeight: tabCol.implicitHeight
                        radius: 16
                        color: pal.panel
                        border.color: pal.line
                        enabled: !win.busy
                        ColumnLayout {
                            id: tabCol
                            width: parent.width
                            spacing: 0
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: tabFlow.implicitHeight + 16
                                color: pal.panel2
                                radius: 16
                                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 16; color: pal.panel2 }
                                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pal.line }
                                Flow {
                                    id: tabFlow
                                    x: 8; y: 8; width: parent.width - 16
                                    spacing: 4
                                    Repeater {
                                        model: [
                                            { id: "extras", label: tr("Extras") }, { id: "saves", label: tr("Saves") },
                                            { id: "look", label: tr("Look and sound") }, { id: "dest", label: tr("Destination") },
                                            { id: "adv", label: tr("Advanced") }
                                        ]
                                        Btn {
                                            required property var modelData
                                            text: modelData.label
                                            tone: "chip"; selected: gamePage.tab === modelData.id
                                            role: Accessible.PageTab
                                            onClicked: gamePage.tab = modelData.id
                                        }
                                    }
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.margins: 20
                                Layout.topMargin: 8
                                spacing: 0

                                // -- extras
                                ColumnLayout {
                                    visible: gamePage.tab === "extras"
                                    Layout.fillWidth: true
                                    spacing: 0
                                    SRow {
                                        line: false
                                        title: tr("Update"); sub: app.hasUpdate ? app.updateText : tr("None"); dot: app.hasUpdate ? "ok" : "idle"
                                        Btn { compact: true; text: tr("Choose"); accessibleName: tr("Choose the update"); onClicked: app.chooseExtra("update") }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: tr("Remove the update"); tone: "danger"; visible: app.hasUpdate; onClicked: app.removeExtra("update") }
                                    }
                                    SRow {
                                        title: "DLC"; sub: app.hasDlc ? app.dlcText : tr("None"); dot: app.hasDlc ? "ok" : "idle"
                                        Btn { compact: true; text: tr("Choose"); accessibleName: tr("Choose the DLC"); onClicked: app.chooseExtra("dlc") }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: tr("Remove the DLC"); tone: "danger"; visible: app.hasDlc; onClicked: app.removeExtra("dlc") }
                                    }
                                    SRow {
                                        title: tr("Mods"); sub: app.mods.length > 0 || app.modText === "Unpacking..." ? tr(app.modText) : tr("For Luma3DS or an emulator, loose game files or an .xdelta patch. With a mod, the game counts as untested."); dot: app.hasMod ? "ok" : "idle"
                                        Btn { compact: true; text: tr("File"); accessibleName: tr("Add a mod file (.zip, .7z, .rar or .xdelta)"); onClicked: app.chooseMod("zip") }
                                        Btn { compact: true; text: tr("Folder"); accessibleName: tr("Add a mod folder"); onClicked: app.chooseMod("folder") }
                                    }
                                    // the game's mods, in the order they go on: each on or off, moved, or taken off the list
                                    Repeater {
                                        model: app.mods
                                        SRow {
                                            required property var modelData
                                            required property int index
                                            line: false
                                            title: modelData.name
                                            sub: modelData.what + (modelData.on ? "" : "  ·  " + tr("off"))
                                            Toggle { on: modelData.on; accessibleName: tr("Use this mod"); onToggled: app.toggleMod(index) }
                                            Btn { compact: true; text: "↑"; tip: tr("Move up"); accessibleName: tr("Move the mod up"); visible: index > 0; onClicked: app.moveMod(index, -1) }
                                            Btn { compact: true; text: "↓"; tip: tr("Move down"); accessibleName: tr("Move the mod down"); visible: index < app.mods.length - 1; onClicked: app.moveMod(index, 1) }
                                            Btn { compact: true; text: tr("Remove"); accessibleName: tr("Remove the mod"); tone: "danger"; onClicked: app.removeMod(index) }
                                        }
                                    }
                                    Label {
                                        visible: app.mods.length > 1
                                        Layout.fillWidth: true; Layout.topMargin: 4
                                        text: tr("Mods go on from the top down: one lower in the list wins where two change the same file.")
                                        color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                    }
                                    SRow {
                                        visible: app.hasMod
                                        title: tr("Separate game on the Wii U"); sub: app.separateMod ? tr("Installed next to the normal game, with its own ID and save. Its name and pictures are under Look and sound") : tr("Replaces the normal game and uses its save")
                                        Toggle { on: app.separateMod; accessibleName: tr("Separate game on the Wii U"); onToggled: (on) => app.setSeparateMod(on) }
                                    }
                                    SRow {
                                        visible: app.hasMod && app.separateMod
                                        title: tr("Start with the normal game's save"); sub: app.hasSave && app.vanillaSave ? tr("The 3DS save you added is used instead") : app.vanillaSave ? tr("Copied once, if the modded game has no save yet. The normal game's save stays as it is") : tr("Starts with a new save")
                                        Toggle { on: app.vanillaSave; accessibleName: tr("Start with the normal game's save"); onToggled: (on) => app.setVanillaSave(on) }
                                    }
                                    SRow {
                                        title: tr("More mods"); sub: app.storeGame ? "GameBanana  ·  " + app.storeGame : tr("From GameBanana, downloaded straight into this list")
                                        Btn { compact: true; text: tr("Another game"); accessibleName: tr("Choose which game on GameBanana"); visible: app.storeState === "done" || app.storeState === "failed"; enabled: !app.storeBusy; onClicked: app.findStoreGame() }
                                        Btn { compact: true; text: app.storeState === "" ? tr("Show mods") : tr("Close"); onClicked: app.storeState === "" ? app.openStore() : app.closeStore() }
                                    }
                                    // GameBanana's mods for this game
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        visible: app.storeState !== ""
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            visible: app.storeGame !== ""
                                            TextField {
                                                id: storeField
                                                width: 220; height: 32
                                                text: app.storeSearch
                                                placeholderText: tr("Search mods")
                                                Accessible.name: tr("Search mods")
                                                color: pal.text; placeholderTextColor: pal.muted
                                                background: Rectangle { radius: 8; color: pal.panel2; border.color: parent.activeFocus ? pal.accent : pal.line }
                                                onAccepted: app.searchStore(text)
                                            }
                                            Btn { compact: true; text: tr("Search"); enabled: !app.storeBusy; onClicked: app.searchStore(storeField.text) }
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: app.storeState === "looking" ? tr("Looking...") : app.storeText ? tr(app.storeText)
                                                : app.storeState === "games" ? (app.storeGames.length > 0 ? tr("Which game is it on GameBanana?") : tr("GameBanana doesn't have this game."))
                                                : app.storeMods.length === 0 ? tr("No mods found.") : tr("Plugins and saves don't work; the Builder checks each mod when you add it.")
                                            color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                        }
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            visible: app.storeState === "games"
                                            Repeater {
                                                model: app.storeGames
                                                Btn { required property var modelData; compact: true; text: modelData.name; onClicked: app.pickStoreGame(modelData.id) }
                                            }
                                        }
                                        Repeater {
                                            model: app.storeMods
                                            ColumnLayout {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                spacing: 0
                                                SRow {
                                                    line: false
                                                    title: modelData.name
                                                    sub: modelData.by + (modelData.kind ? "  ·  " + modelData.kind : "")
                                                    RoundImage { width: 96; height: 54; radius: 8; source: modelData.picture; fallback: modelData.name }
                                                    Btn { compact: true; text: tr("Page"); accessibleName: tr("Open the mod's page") + ": " + modelData.name; onClicked: app.openStorePage(modelData.id) }
                                                    Btn {
                                                        readonly property bool here: app.storeBusy && app.storeMod === modelData.id
                                                        compact: true; text: here ? tr("Stop") : tr("Add"); accessibleName: text + ": " + modelData.name
                                                        enabled: here || !app.storeBusy; onClicked: here ? app.stopStore() : app.addStoreMod(modelData.id)
                                                    }
                                                }
                                                Repeater {
                                                    model: app.storeMod === modelData.id ? app.storeFiles : []
                                                    SRow {
                                                        id: fileRow
                                                        required property var modelData
                                                        line: false
                                                        title: "   " + modelData.file; sub: "   " + modelData.text
                                                        Btn { compact: true; text: tr("Download"); accessibleName: text + ": " + fileRow.modelData.file; enabled: !app.storeBusy; onClicked: app.addStoreFile(fileRow.modelData.id) }
                                                    }
                                                }
                                            }
                                        }
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            visible: app.storeState === "done" && (app.storePage > 1 || app.storeMore)
                                            Btn { compact: true; text: tr("Previous"); enabled: !app.storeBusy && app.storePage > 1; onClicked: app.turnStorePage(-1) }
                                            Btn { compact: true; text: tr("Next"); enabled: !app.storeBusy && app.storeMore; onClicked: app.turnStorePage(1) }
                                        }
                                    }
                                    Label {
                                        Layout.fillWidth: true; Layout.topMargin: 10
                                        text: tr("Drop an update, DLC or mod on the window and it lands here. What you choose is remembered for this game.")
                                        color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                    }
                                }

                                // -- saves
                                ColumnLayout {
                                    visible: gamePage.tab === "saves"
                                    Layout.fillWidth: true
                                    spacing: 0
                                    SRow {
                                        line: false
                                        title: tr("3DS save to bring along"); sub: app.saveText; dot: app.hasSave ? "ok" : "idle"
                                        Btn { compact: true; text: tr("Choose"); accessibleName: "Choose a 3DS save to pack in"; onClicked: app.bringSave() }
                                        Btn { compact: true; text: tr("Edit"); accessibleName: tr("Edit the save"); tone: "primary"; visible: app.hasSave && !app.saveEditing; onClicked: app.editSave() }
                                        Btn { compact: true; text: tr("Use original"); accessibleName: tr("Use the save as you brought it"); visible: app.saveEditing; onClicked: app.useOriginalSave() }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: "Remove the 3DS save"; tone: "danger"; visible: app.hasSave; onClicked: app.removeSave() }
                                    }
                                    Label {
                                        Layout.fillWidth: true; Layout.topMargin: 10
                                        text: app.saveEditing ? tr("You're editing the Builder's own copy: your backup folder isn't touched. A backup is made before each change.")
                                                              : tr("A save folder made by Checkpoint or JKSM on your 3DS, or an emulator's save folder. It goes into the build, and the game starts with it.")
                                        color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                    }

                                    // the editor
                                    ColumnLayout {
                                        id: saveEditor
                                        visible: app.saveEditing
                                        Layout.fillWidth: true
                                        Layout.topMargin: 14
                                        spacing: 10
                                        Label { text: tr("Files in the save"); color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            Repeater {
                                                model: app.saveFiles
                                                Btn {
                                                    required property var modelData
                                                    compact: true; tone: "chip"
                                                    text: modelData.name + "  ·  " + (modelData.size >= 1024 ? Math.round(modelData.size / 1024) + " KB" : modelData.size + " B")
                                                    accessibleName: modelData.name
                                                    selected: app.saveFile === modelData.name
                                                    onClicked: app.selectSaveFile(modelData.name)
                                                }
                                            }
                                        }
                                        Row {
                                            spacing: 6
                                            Btn { compact: true; text: tr("Replace file"); accessibleName: tr("Replace this file with one from the PC"); onClicked: app.replaceSaveFile(app.saveFile) }
                                            Btn { compact: true; text: tr("Save file as"); accessibleName: tr("Save this file on the PC"); onClicked: app.exportSaveFile(app.saveFile) }
                                        }
                                        Label { text: tr("A value in the file"); color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold; Layout.topMargin: 6 }
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            TextField {
                                                id: offsetField
                                                width: 120; height: 32
                                                placeholderText: tr("Offset (0x1A0)")
                                                Accessible.name: tr("Offset")
                                                color: pal.text; placeholderTextColor: pal.muted
                                                background: Rectangle { radius: 8; color: pal.panel2; border.color: parent.activeFocus ? pal.accent : pal.line }
                                            }
                                            Pick {
                                                id: bitsBox
                                                width: 100; height: 32
                                                Accessible.name: tr("Size of the value")
                                                model: ["8-bit", "16-bit", "32-bit"]
                                                currentIndex: 1
                                            }
                                            Btn { compact: true; text: tr("Read"); accessibleName: tr("Read the value"); onClicked: app.readSaveValue(offsetField.text, [8, 16, 32][bitsBox.currentIndex]) }
                                            TextField {
                                                id: valueField
                                                width: 120; height: 32
                                                text: app.saveValue
                                                placeholderText: tr("Value")
                                                Accessible.name: tr("Value")
                                                color: pal.text; placeholderTextColor: pal.muted
                                                background: Rectangle { radius: 8; color: pal.panel2; border.color: parent.activeFocus ? pal.accent : pal.line }
                                            }
                                            Btn { compact: true; tone: "primary"; text: tr("Write"); accessibleName: tr("Write the value"); onClicked: app.writeSaveValue(offsetField.text, [8, 16, 32][bitsBox.currentIndex], valueField.text) }
                                        }
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            TextField {
                                                id: findField
                                                width: 220; height: 32
                                                placeholderText: tr("Find text or bytes (1F 00 A2)")
                                                Accessible.name: tr("Find in the file")
                                                color: pal.text; placeholderTextColor: pal.muted
                                                background: Rectangle { radius: 8; color: pal.panel2; border.color: parent.activeFocus ? pal.accent : pal.line }
                                                onAccepted: app.findInSave(text)
                                            }
                                            Btn { compact: true; text: tr("Find next"); onClicked: app.findInSave(findField.text) }
                                            Label { height: 32; verticalAlignment: Text.AlignVCenter; text: app.saveFound === "Not found" ? tr("Not found") : app.saveFound; color: pal.muted; font.pixelSize: 13 }
                                        }
                                        Rectangle {
                                            Layout.fillWidth: true
                                            implicitHeight: hexText.implicitHeight + 20
                                            radius: 10
                                            color: pal.logBg
                                            clip: true
                                            Label { id: hexText; x: 10; y: 10; text: app.saveHex; color: pal.logText; font.family: T.mono; font.pixelSize: 12; textFormat: Text.PlainText }
                                        }
                                        Row {
                                            spacing: 6
                                            Btn { compact: true; text: "◀"; accessibleName: tr("Previous page"); enabled: app.savePage > 0; onClicked: app.saveGoPage(app.savePage - 1) }
                                            Label { height: 32; verticalAlignment: Text.AlignVCenter; text: tr("Page") + " " + (app.savePage + 1) + " / " + app.savePages; color: pal.muted; font.pixelSize: 13 }
                                            Btn { compact: true; text: "▶"; accessibleName: tr("Next page"); enabled: app.savePage + 1 < app.savePages; onClicked: app.saveGoPage(app.savePage + 1) }
                                        }
                                        Label { text: tr("Backups"); color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold; Layout.topMargin: 6 }
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            Pick {
                                                id: backupBox
                                                width: 220; height: 32
                                                Accessible.name: tr("Backups")
                                                model: app.saveBackups
                                                enabled: app.saveBackups.length > 0
                                            }
                                            Btn { compact: true; text: tr("Restore"); accessibleName: tr("Restore this backup"); enabled: app.saveBackups.length > 0; onClicked: app.restoreSaveBackup(backupBox.currentText) }
                                            Btn { compact: true; text: tr("Export for 3DS"); accessibleName: tr("Export the save for Checkpoint on the 3DS"); onClicked: app.exportSave() }
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: tr("A 3DS game keeps its numbers little-endian. Change one thing at a time and test it: a wrong value can make the game start a new save.")
                                            color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                        }
                                    }
                                }

                                // -- look and sound
                                ColumnLayout {
                                    visible: gamePage.tab === "look"
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Label {
                                        visible: app.separateMod && app.hasMod
                                        Layout.fillWidth: true
                                        text: tr("These are the name, pictures and sound of the modded version.")
                                        color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                    }
                                    SRow {
                                        Layout.bottomMargin: 8
                                        title: tr("Name on the Wii U"); sub: app.outputFormat === "homebrew" ? tr("A Homebrew game with another name may start with a new save") : ""
                                        TextField {
                                            implicitWidth: 300; implicitHeight: 32
                                            text: app.ownName
                                            maximumLength: 100
                                            placeholderText: app.separateMod && app.hasMod ? app.gameName + " (Modded)" : tr("The game's own name")
                                            Accessible.name: tr("Name on the Wii U")
                                            color: pal.text; placeholderTextColor: pal.muted
                                            background: Rectangle { radius: 8; color: pal.panel2; border.color: parent.activeFocus ? pal.accent : pal.line }
                                            onEditingFinished: { app.setOwnName(text); text = Qt.binding(() => app.ownName) }
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true; Layout.bottomMargin: 8
                                        spacing: 6
                                        Label { text: tr("Start-up screens"); color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold; Layout.rightMargin: 6 }
                                        Btn { compact: true; tone: "chip"; text: "Virtual Console"; accessibleName: "As the Virtual Console shows a game"; selected: app.artStyle === "console"; role: Accessible.RadioButton; onClicked: app.setArtStyle("console") }
                                        Btn { compact: true; tone: "chip"; text: tr("Art only"); accessibleName: "Art on its own"; selected: app.artStyle === "picture"; role: Accessible.RadioButton; onClicked: app.setArtStyle("picture") }
                                        Item { Layout.fillWidth: true }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true; Layout.bottomMargin: 6
                                        spacing: 14
                                        ColumnLayout {
                                            spacing: 4
                                            RoundImage { Layout.preferredWidth: 192; Layout.preferredHeight: 108; radius: 10; source: app.hasArt ? app.artUrl : ""; fallback: tr("The game's own icon") }
                                            Label { text: tr("TV start-up"); color: pal.muted; font.pixelSize: 12 }
                                        }
                                        ColumnLayout {
                                            spacing: 4
                                            RoundImage { Layout.preferredWidth: 108; Layout.preferredHeight: 108; radius: 10; source: app.tileUrl || app.icon; fallback: app.gameName }
                                            Label { text: tr("Wii U Menu icon"); color: pal.muted; font.pixelSize: 12 }
                                        }
                                        Item { Layout.fillWidth: true }
                                    }
                                    // other art to choose from: SteamGridDB's banners, GameTDB's cover, the title screen
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        spacing: 6
                                        visible: app.coverState !== ""
                                        Label {
                                            Layout.fillWidth: true
                                            text: app.coverState === "looking" ? tr("Looking for pictures...")
                                                : app.coverState === "badkey" ? tr("SteamGridDB turned the key down. Check it under Settings.")
                                                : app.coverState === "failed" || app.coverChoices.length === 0 ? tr("No pictures found. With a SteamGridDB key (Settings) there are more.")
                                                : tr("Click one to use it as the start-up art.")
                                            color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                        }
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 8
                                            Repeater {
                                                model: app.coverChoices
                                                Item {
                                                    required property var modelData
                                                    width: 176; height: 112
                                                    RoundImage { anchors.fill: parent; anchors.margins: 3; radius: 8; source: modelData.url; fallback: modelData.source }
                                                    Rectangle { anchors.fill: parent; radius: 11; color: "transparent"; border.color: app.artUrl === modelData.url ? pal.accent : pal.line; border.width: app.artUrl === modelData.url ? 3 : 1 }
                                                    Badge { x: 8; y: parent.height - height - 8; text: modelData.source; tone: "info" }
                                                    Hit { name: tr("Use this picture") + ": " + modelData.source; ringRadius: 11; onActivated: app.pickCover(modelData.path) }
                                                }
                                            }
                                        }
                                    }
                                    SRow {
                                        title: tr("Start-up art"); sub: tr(app.artText); dot: app.hasArt ? "ok" : "idle"
                                        Btn { compact: true; text: tr("More choices"); accessibleName: tr("Show more pictures to choose from"); enabled: app.coverState !== "looking"; onClicked: app.findCoverChoices() }
                                        Btn { compact: true; text: tr("Choose"); accessibleName: tr("Choose start-up art"); onClicked: app.chooseArt() }
                                        Btn { compact: true; text: tr("Default"); accessibleName: tr("Restore the default art"); visible: app.artOwn; onClicked: app.findArt() }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: tr("Remove the art and icon"); tone: "danger"; visible: app.hasArt; onClicked: app.removeArt() }
                                    }
                                    // Wii U Menu icons to choose from: SteamGridDB's, GameTDB's cover
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.bottomMargin: 8
                                        spacing: 6
                                        visible: app.iconState !== ""
                                        Label {
                                            Layout.fillWidth: true
                                            text: app.iconState === "looking" ? tr("Looking for pictures...")
                                                : app.iconState === "badkey" ? tr("SteamGridDB turned the key down. Check it under Settings.")
                                                : app.iconState === "failed" || app.iconChoices.length === 0 ? tr("No pictures found. With a SteamGridDB key (Settings) there are more.")
                                                : tr("Click one to use it as the Wii U Menu icon.")
                                            color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                        }
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 8
                                            Repeater {
                                                model: app.iconChoices
                                                Item {
                                                    required property var modelData
                                                    width: 112; height: 112
                                                    RoundImage { anchors.fill: parent; anchors.margins: 3; radius: 8; source: modelData.url; fallback: modelData.source }
                                                    Rectangle { anchors.fill: parent; radius: 11; color: "transparent"; border.color: app.iconArtUrl === modelData.url ? pal.accent : pal.line; border.width: app.iconArtUrl === modelData.url ? 3 : 1 }
                                                    Badge { x: 8; y: parent.height - height - 8; text: modelData.source; tone: "info" }
                                                    Hit { name: tr("Use this picture") + ": " + modelData.source; ringRadius: 11; onActivated: app.pickIcon(modelData.path) }
                                                }
                                            }
                                        }
                                    }
                                    SRow {
                                        title: tr("Wii U Menu icon"); sub: tr(app.iconText); dot: app.hasIconArt ? "ok" : "idle"
                                        Btn { compact: true; text: tr("More choices"); accessibleName: tr("Show more icons to choose from"); enabled: app.iconState !== "looking"; onClicked: app.findIconChoices() }
                                        Btn { compact: true; text: tr("Choose"); accessibleName: tr("Choose a Wii U Menu icon"); onClicked: app.chooseIcon() }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: tr("Remove the icon picture"); tone: "danger"; visible: app.hasIconArt; onClicked: app.removeIcon() }
                                    }
                                    SRow {
                                        title: tr("GamePad start-up"); sub: tr(app.padArtText); dot: app.hasPadArt ? "ok" : "idle"
                                        Btn { compact: true; text: tr("Choose"); accessibleName: tr("Choose a GamePad start-up picture"); onClicked: app.choosePadArt() }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: tr("Remove the GamePad picture"); tone: "danger"; visible: app.hasPadArt; onClicked: app.removePadArt() }
                                    }
                                    SRow {
                                        title: tr("GamePad bezel")
                                        sub: tr(app.bezelText) + (app.hasBezel ? "" : app.autoBezel ? " · " + tr("made from its art when it's built") : " · " + tr("black beside the screens"))
                                        dot: app.hasBezel || app.autoBezel ? "ok" : "idle"
                                        RoundImage { visible: app.hasBezel && app.bezelUrl.length > 0; width: 96; height: 54; radius: 8; source: app.bezelUrl; fallback: "" }
                                        Btn { compact: true; text: tr("From game art"); accessibleName: tr("Make a bezel from the game's art"); tip: tr("The game's art beside the GamePad's screens, in place of black"); onClicked: app.artBezel() }
                                        Btn { compact: true; text: tr("Choose"); accessibleName: tr("Choose a GamePad bezel"); onClicked: app.chooseBezel() }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: tr("Remove the bezel"); tone: "danger"; visible: app.hasBezel; onClicked: app.removeBezel() }
                                    }
                                    Label { text: tr("Sound"); color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold; Layout.topMargin: 18; Layout.bottomMargin: 4 }
                                    SRow {
                                        title: tr("This game's start-up sound")
                                        sub: app.hasGameSound ? tr("Its own sound, for this game only") : app.soundSet ? tr("Your default sound (Settings)") : tr("None: the game starts silently")
                                        dot: app.hasGameSound ? "ok" : "idle"
                                        Btn { compact: true; text: "▶"; accessibleName: tr("Play this game's sound"); visible: app.hasGameSound; onClicked: app.previewSound("game") }
                                        Btn { compact: true; text: tr("Game's jingle"); accessibleName: tr("Use the game's own HOME Menu jingle"); tip: tr("The short tune the 3DS plays when the game's banner opens"); onClicked: app.useGameJingle() }
                                        Btn { compact: true; text: tr("Choose WAV"); accessibleName: tr("Choose this game's start-up sound"); onClicked: app.chooseGameSound() }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: tr("Remove the game's sound"); tone: "danger"; visible: app.hasGameSound; onClicked: app.removeGameSound() }
                                    }
                                    SRow {
                                        title: tr("Default start-up sound")
                                        sub: app.soundSet ? tr("Plays for every game without a sound of its own") : tr("None set")
                                        dot: app.soundSet ? "ok" : "idle"
                                        Btn { compact: true; text: "▶"; accessibleName: tr("Play the default sound"); visible: app.soundSet; onClicked: app.previewSound("default") }
                                        Btn { compact: true; text: tr("Choose WAV"); accessibleName: "Choose the start-up sound"; onClicked: app.chooseSound() }
                                        Btn { compact: true; text: tr("Remove"); accessibleName: "Remove the start-up sound"; tone: "danger"; visible: app.soundSet; onClicked: app.removeSound() }
                                    }
                                    Label {
                                        Layout.fillWidth: true; Layout.topMargin: 10
                                        text: tr("A WAV file becomes the Wii U's .btsnd when you choose it.")
                                        color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                    }
                                }

                                // -- where it goes
                                ColumnLayout {
                                    visible: gamePage.tab === "dest"
                                    Layout.fillWidth: true
                                    spacing: 8
                                    SRow {
                                        title: tr("Output format")
                                        Pick {
                                            property var keys: ["wup", "wup-update", "homebrew"]
                                            model: [tr("WUP install"), tr("WUP update"), tr("Homebrew")]
                                            currentIndex: keys.indexOf(app.outputFormat)
                                            onActivated: index => app.setOutputFormat(keys[index])
                                        }
                                    }
                                    SRow {
                                        visible: app.outputFormat === "wup-update"
                                        title: tr("Installed base manifest")
                                        sub: app.wupBaseText
                                        Btn { compact: true; text: tr("Choose"); onClicked: app.chooseWupBase() }
                                    }
                                    SRow {
                                        visible: app.outputFormat === "wup-update"
                                        title: tr("WUP update contents")
                                        Pick {
                                            model: [tr("Binary only"), tr("Binary + shaders")]
                                            currentIndex: app.wupUpdateParts === "binary" ? 0 : 1
                                            onActivated: index => app.setWupUpdateParts(index === 0 ? "binary" : "both")
                                        }
                                    }
                                    SRow {
                                        visible: app.outputFormat !== "homebrew"
                                        title: app.outputFormat === "wup-update" ? tr("Update version") : tr("Base version")
                                        SpinBox {
                                            editable: true; from: app.outputFormat === "wup-update" ? 1 : 0; to: 65535
                                            value: app.outputFormat === "wup-update" ? app.wupUpdateVersion : app.wupBaseVersion
                                            onValueModified: app.outputFormat === "wup-update" ? app.setWupUpdateVersion(value) : app.setWupBaseVersion(value)
                                        }
                                    }
                                    SRow {
                                        visible: app.outputFormat === "homebrew"
                                        title: tr("Homebrew contents")
                                        Pick {
                                            property var keys: ["full", "binary", "shaders", "both"]
                                            model: [tr("Full game"), tr("Binary only"), tr("Shaders only"), tr("Binary + shaders")]
                                            currentIndex: keys.indexOf(app.homebrewParts)
                                            onActivated: index => app.setHomebrewParts(keys[index])
                                        }
                                    }
                                    Repeater {
                                        model: app.cards
                                        Rectangle {
                                            required property var modelData
                                            readonly property bool chosen: app.target === "card" && !!modelData.chosen
                                            Layout.fillWidth: true
                                            implicitHeight: 56
                                            radius: 12
                                            color: chosen ? pal.navActive : pal.panel
                                            border.color: chosen ? pal.accent : pal.line
                                            border.width: chosen ? 2 : 1
                                            Label { x: 16; anchors.verticalCenter: parent.verticalCenter; text: tr("SD card") + "  " + modelData.label; color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                                            Badge { visible: !!modelData.wiiu; anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter; text: tr("Wii U card"); tone: "info" }
                                            Hit { name: tr("SD card") + " " + modelData.label; role: Accessible.RadioButton; checked: parent.chosen; ringRadius: 12; onActivated: app.pickCard(modelData.path) }
                                        }
                                    }
                                    Label { visible: app.cards.length === 0; text: tr("No SD card found. Put one in, then look again."); color: pal.muted; font.pixelSize: 13 }
                                    Rectangle {
                                        readonly property bool chosen: app.target === "wiiu"
                                        Layout.fillWidth: true
                                        implicitHeight: 56
                                        radius: 12
                                        color: chosen ? pal.navActive : pal.panel
                                        border.color: chosen ? pal.accent : pal.line
                                        border.width: chosen ? 2 : 1
                                        Column {
                                            x: 16; anchors.verticalCenter: parent.verticalCenter
                                            Label { text: tr("Straight to the Wii U, over the network"); color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                                            Label { text: app.wiiuAddress ? tr("Wii U at") + " " + app.wiiuAddress + " · ftpiiu" : tr("Set the Wii U's address in Settings"); color: pal.muted; font.pixelSize: 12 }
                                        }
                                        Hit { name: tr("Straight to the Wii U, over the network"); role: Accessible.RadioButton; checked: parent.chosen; ringRadius: 12; onActivated: app.setTarget("wiiu") }
                                        Btn { anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; compact: true; text: tr("Settings"); accessibleName: tr("Wii U address settings"); onClicked: win.page = "settings" }
                                    }
                                    Rectangle {
                                        readonly property bool chosen: app.target === "folder"
                                        Layout.fillWidth: true
                                        implicitHeight: 56
                                        radius: 12
                                        color: chosen ? pal.navActive : pal.panel
                                        border.color: chosen ? pal.accent : pal.line
                                        border.width: chosen ? 2 : 1
                                        Label { x: 16; anchors.verticalCenter: parent.verticalCenter; text: tr("A folder on this PC"); color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                                        Hit { name: tr("A folder on this PC"); role: Accessible.RadioButton; checked: parent.chosen; ringRadius: 12; onActivated: app.setTarget("folder") }
                                        Btn { anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; compact: true; text: tr("Choose folder"); onClicked: app.chooseFolder() }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Label { text: app.destText; color: pal.muted; font.pixelSize: 13; Layout.fillWidth: true; elide: Text.ElideMiddle }
                                        Btn { compact: true; text: tr("Look again"); accessibleName: tr("Look again for SD cards"); onClicked: app.refreshCards() }
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: tr("Afterwards: put the card in your Wii U and install with WUP Installer GX2. If an older build of the game is installed, delete that first.")
                                        color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                                    }
                                }

                                // -- advanced
                                ColumnLayout {
                                    visible: gamePage.tab === "adv"
                                    Layout.fillWidth: true
                                    spacing: 0
                                    SRow {
                                        line: false
                                        title: tr("Game language"); sub: tr("Used when the game supports it")
                                        Pick {
                                            width: 200
                                            Accessible.name: "Game language"
                                            model: app.gameLanguages
                                            currentIndex: app.gameLanguage ? app.gameLanguages.indexOf(app.gameLanguage) : 0
                                            onActivated: app.setGameLanguage(currentText)
                                        }
                                    }
                                    SRow {
                                        title: tr("Right stick as Circle Pad Pro"); sub: tr("For games and mods that use the Circle Pad Pro or C-stick. Others play the same either way.")
                                        Toggle { on: app.circlePadPro; accessibleName: tr("Right stick as Circle Pad Pro"); onToggled: (on) => app.setCirclePadPro(on) }
                                    }
                                    SRow {
                                        title: tr("Remembered for this game"); sub: tr("Its update, DLC, mod and language come back when you open it again.")
                                        Btn { compact: true; text: tr("Forget"); accessibleName: tr("Forget what's remembered for this game"); onClicked: app.resetGameOptions() }
                                    }
                                    SRow {
                                        title: tr("In-game menu"); sub: app.gameMenu ? tr("On, for every game you build. Its shortcut is under Settings.") : tr("Off: left out of the games you build.")
                                        Btn { compact: true; text: tr("Settings"); onClicked: win.page = "settings" }
                                    }
                                }
                            }
                        }
                    }
                    // what this build will be, and the buttons
                    Panel {
                        Layout.fillWidth: false
                        Layout.preferredWidth: win.narrow ? 250 : 300
                        Layout.alignment: Qt.AlignTop
                        title: tr("This build")
                        Repeater {
                            model: [
                                { k: tr("Update"), v: app.hasUpdate ? tr("Yes") : tr("No") },
                                { k: "DLC", v: app.hasDlc ? tr("Yes") : tr("No") },
                                { k: tr("Mod"), v: app.hasMod ? tr("Yes") : tr("No") },
                                { k: tr("Save"), v: app.hasSave ? tr("Yes") : tr("No") },
                                { k: tr("Start-up"), v: app.artStyle === "console" ? "Virtual Console" : tr("Art only") },
                                { k: tr("Goes to"), v: tr(app.destText) || tr("Not chosen") }
                            ]
                            RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                Label { text: modelData.k; color: pal.muted; font.pixelSize: 13; Layout.preferredWidth: 80 }
                                Label { text: modelData.v; color: pal.text; font.pixelSize: 13; font.weight: Font.Medium; Layout.fillWidth: true; elide: Text.ElideMiddle }
                            }
                        }
                        Rectangle {
                            visible: win.missingFiles
                            Layout.fillWidth: true
                            implicitHeight: miss.implicitHeight + 16
                            radius: 10
                            color: pal.dangerBg
                            Label {
                                id: miss
                                x: 10; y: 8; width: parent.width - 20
                                text: tr("Some files are missing. Settings shows which.")
                                color: pal.dangerFg; font.pixelSize: 12; wrapMode: Text.WordWrap
                            }
                            Hit { name: tr("Settings"); onActivated: win.page = "settings" }
                        }
                        Label {
                            Layout.fillWidth: true
                            text: tr("The first build takes a while: the code is recompiled and the shaders compiled ahead. Building again reuses what's cached.")
                            color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                        }
                        Btn {
                            Layout.fillWidth: true
                            implicitHeight: 48
                            text: tr("Build It!"); accessibleName: "Build It!"
                            tone: "primary"
                            enabled: !win.busy
                            onClicked: app.build()
                        }
                        Btn {
                            Layout.fillWidth: true
                            text: tr("Add to queue")
                            enabled: !win.busy
                            onClicked: app.enqueueBuild()
                        }
                    }
                }
            }

            // ---------------- builds: the one running, the queue, and the history
            Page {
                id: buildsPage
                anchors.fill: parent
                visible: win.page === "builds"
                Header { title: tr("Builds") }
                Panel {
                    visible: app.view !== "form" || app.building
                    title: app.view === "failed" ? tr("The build stopped") : app.view === "done" ? tr("Ready to install!") : tr("Building now")
                    sub: app.view === "building" ? app.buildName : app.resultText
                    RowLayout {
                        visible: app.stages.length > 0 && app.view !== "done"
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: app.stages
                            ColumnLayout {
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                spacing: 6
                                Rectangle {
                                    Layout.fillWidth: true; implicitHeight: 6; radius: 3
                                    color: index < app.stage ? pal.accent : index === app.stage ? (app.failed ? pal.red : pal.accentText) : pal.line
                                    SequentialAnimation on opacity {
                                        running: index === app.stage && app.building
                                        loops: Animation.Infinite
                                        onRunningChanged: if (!running) parent.opacity = 1
                                        NumberAnimation { to: 0.4; duration: 600 }
                                        NumberAnimation { to: 1; duration: 600 }
                                    }
                                }
                                Label { text: tr(modelData); color: index <= app.stage ? pal.text : pal.muted; font.pixelSize: 12; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
                            }
                        }
                    }
                    RowLayout {
                        visible: app.view === "building"
                        Layout.fillWidth: true
                        spacing: 10
                        Bar { Layout.fillWidth: true; value: app.progress }
                        Label { text: Math.round(app.progress * 100) + "%"; color: pal.text; font.pixelSize: 13 }
                    }
                    Label { visible: app.view === "building"; text: app.detail; color: pal.muted; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                    Label {
                        visible: app.view === "building" && app.notify
                        text: tr("You get a Windows notification when it ends, also with the window minimised.")
                        color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Btn { text: win.showLog ? tr("Hide details") : tr("Details"); visible: app.view !== "done"; onClicked: win.showLog = !win.showLog }
                        Btn { text: tr("Cancel"); tone: "danger"; visible: app.view === "building" && !app.queueRunning; enabled: app.building; onClicked: app.cancel() }
                        Btn { text: tr("Open folder"); tone: "primary"; visible: app.view === "done"; enabled: !win.busy; onClicked: app.openFolder() }
                        Btn { text: tr("Build another"); visible: app.view === "done"; enabled: !win.busy; onClicked: { app.back(); win.page = "games" } }
                        Btn { text: tr("Back"); visible: app.view === "failed"; enabled: !win.busy; onClicked: { app.back(); win.page = "game" } }
                    }
                    LogPanel { visible: win.showLog && app.view !== "done" }
                }
                Panel {
                    visible: app.view === "form" && !app.building
                    title: tr("No build running")
                    sub: tr("Open a game and press Build It!, or build one again from Your games.")
                    Btn { text: tr("Your games"); onClicked: win.page = "games" }
                }
                Panel {
                    visible: app.queueItems.length > 0
                    title: tr("Queue")
                    sub: tr("Each game builds with the options it had when you added it.")
                    Repeater {
                        model: app.queueItems
                        SRow {
                            required property var modelData
                            required property int index
                            title: modelData.name
                            sub: tr(modelData.status) + (modelData.detail ? " · " + modelData.detail : "")
                            dot: modelData.status === "Done" || modelData.status === "Building" ? "ok" : modelData.status === "Failed" ? "bad" : "idle"
                            Btn {
                                compact: true; text: tr("Remove"); tone: "danger"
                                accessibleName: "Remove " + modelData.name + " from the queue"
                                visible: modelData.status === "Queued"
                                enabled: !win.busy
                                onClicked: app.removeQueued(index)
                            }
                        }
                    }
                    Row {
                        spacing: 8
                        Btn {
                            text: app.queueRunning ? tr("Stop queue") : tr("Run queue")
                            tone: app.queueRunning ? "danger" : "primary"
                            enabled: app.queueRunning || (!win.busy && app.queuePending > 0)
                            onClicked: app.queueRunning ? app.cancel() : app.startQueue()
                        }
                        Btn { text: tr("Clear queue"); enabled: !win.busy; onClicked: app.clearQueue() }
                    }
                }
                LogsPanel { }
                Panel {
                    id: stats
                    visible: app.history.length > 0
                    title: tr("Your statistics")
                    sub: tr("From your last builds, as the Builder remembers them.")
                    readonly property var hist: app.history
                    readonly property int ok: hist.filter(h => h.ok).length
                    readonly property real seconds: hist.reduce((a, h) => a + (h.seconds || 0), 0)
                    readonly property var okSeconds: hist.filter(h => h.ok && h.seconds > 0).map(h => h.seconds)
                    readonly property var names: hist.map(h => h.name).filter(n => n)
                    readonly property var most: {
                        const n = {}
                        let best = "", count = 0
                        for (const x of names) { n[x] = (n[x] || 0) + 1; if (n[x] > count) { best = x; count = n[x] } }
                        return { name: best, count: count }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: win.narrow ? 2 : 4
                        columnSpacing: 10; rowSpacing: 10
                        Repeater {
                            model: [{ label: tr("Builds"), value: String(stats.hist.length) },
                                    { label: tr("Succeeded"), value: (stats.hist.length ? Math.round(100 * stats.ok / stats.hist.length) : 0) + "%" },
                                    { label: tr("Time building"), value: duration(stats.seconds) },
                                    { label: tr("Games"), value: String(new Set(stats.names).size) }]
                            Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 84
                                radius: 18
                                color: pal.navActive
                                Column {
                                    x: 16; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                                    Label { text: modelData.label; color: pal.muted; font.pixelSize: 13; font.weight: Font.DemiBold }
                                    Label { text: modelData.value; color: pal.text; font.family: T.display; font.pixelSize: 28; font.weight: Font.Black }
                                }
                            }
                        }
                    }
                    Label {
                        visible: stats.most.count > 1
                        text: tr("Built most") + ": " + stats.most.name + " (" + stats.most.count + "x)"
                        color: pal.muted; font.pixelSize: 13
                    }
                    Label {
                        visible: stats.okSeconds.length > 0
                        text: tr("A build takes about") + " " + duration(stats.okSeconds.reduce((a, b) => a + b, 0) / Math.max(1, stats.okSeconds.length))
                              + (stats.hist.length - stats.ok > 0 ? "  ·  " + (stats.hist.length - stats.ok) + " " + tr("failed") : "")
                        color: pal.muted; font.pixelSize: 13
                    }
                }
                Panel {
                    title: tr("History")
                    sub: app.history.length ? "" : tr("Builds that finished show up here.")
                    Repeater {
                        model: app.history
                        SRow {
                            required property var modelData
                            required property int index
                            title: modelData.name
                            sub: (modelData.ok ? tr("Done") : tr("Failed")) + " · " + modelData.when + (modelData.duration ? " · " + modelData.duration : "")
                                 + (modelData.dest ? " · " + modelData.dest : "") + (modelData.ok ? "" : "\n" + modelData.detail)
                            dot: modelData.ok ? "ok" : "bad"
                            Btn { compact: true; text: tr("Open folder"); visible: modelData.ok; onClicked: app.openHistoryFolder(index) }
                            Btn { compact: true; tone: "ghost"; text: tr("How did it play?"); visible: modelData.ok; onClicked: extras.openReport(index, modelData.name) }
                            Btn { compact: true; text: tr("Report a problem"); tone: "ghost"; visible: !modelData.ok; onClicked: app.reportProblem(index) }
                            Btn { compact: true; text: tr("Build again"); accessibleName: tr("Build again") + ": " + modelData.name; enabled: !win.busy && !win.missingFiles; onClicked: app.rebuildGame(modelData.path) }
                        }
                    }
                    Btn { visible: app.history.length > 0; compact: true; tone: "ghost"; text: tr("Clear history"); enabled: !win.busy; onClicked: app.clearHistory() }
                }
            }

            // ---------------- the compatibility list
            Page {
                id: compatPage
                objectName: "compatPage"  // test_window.py filters it
                anchors.fill: parent
                visible: win.page === "compat"
                property string platformFilter: "all"
                property string query: ""
                onPlatformFilterChanged: contentY = 0
                Header {
                    title: tr("Compatibility")
                    sub: tr("Playtests on a Wii U and in Cemu. Limited checks cover start-up or setup scenes. With a mod, every game counts as untested.")
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    TextField {
                        width: 220; height: 36
                        placeholderText: tr("Search")
                        Accessible.name: tr("Search the list")
                        color: pal.text; placeholderTextColor: pal.muted
                        background: Rectangle { radius: 9; color: pal.panel; border.color: parent.activeFocus ? pal.accent : pal.line }
                        onTextChanged: compatPage.query = text
                    }
                    Btn { compact: true; tone: "chip"; text: tr("All platforms"); accessibleName: "Show all platforms"; selected: compatPage.platformFilter === "all"; onClicked: compatPage.platformFilter = "all" }
                    Btn { compact: true; tone: "chip"; text: tr("Plays on Wii U"); accessibleName: "Show games playtested on Wii U"; selected: compatPage.platformFilter === "wiiu"; onClicked: compatPage.platformFilter = "wiiu" }
                    Btn { compact: true; tone: "chip"; text: tr("Plays in Cemu"); accessibleName: "Show games playtested in Cemu"; selected: compatPage.platformFilter === "cemu"; onClicked: compatPage.platformFilter = "cemu" }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 44
                    radius: 12
                    color: pal.panel
                    border.color: pal.line
                    Rectangle { x: 14; width: 8; height: 8; radius: 4; anchors.verticalCenter: parent.verticalCenter; color: app.compatState === "failed" ? pal.red : app.compatFetched ? pal.okDot : pal.track }
                    Label {
                        x: 30; width: parent.width - 30 - refreshBtn.width - 24
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        color: pal.text; font.pixelSize: 13
                        text: app.compatState === "checking" ? tr("Looking on GitHub...")
                            : app.compatState === "failed" ? tr("GitHub couldn't be reached. This is the list this Builder came with.")
                            : app.compatFetched ? tr("Updated from GitHub") + " " + app.compatFetched
                            : tr("The list this Builder came with. New playtests come from GitHub without a new app.")
                    }
                    Btn { id: refreshBtn; compact: true; anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: tr("Check now"); accessibleName: tr("Check GitHub for a newer list"); enabled: app.compatState !== "checking"; onClicked: app.refreshCompat() }
                }
                Panel {
                    padding: 0
                    Repeater {
                        model: app.compatList.filter(g => {
                            if (compatPage.query && g.name.toLowerCase().indexOf(compatPage.query.toLowerCase()) < 0) return false;
                            if (compatPage.platformFilter === "wiiu") return g.wiiu_status === "Complete" || g.wiiu_status === "Plays";
                            if (compatPage.platformFilter === "cemu") return g.cemu_status === "Plays";
                            return true;
                        })
                        Item {
                            id: cRow
                            required property var modelData
                            required property int index
                            objectName: "compatibilityRow"
                            Layout.fillWidth: true
                            implicitHeight: rowCol.implicitHeight + 24
                            Rectangle { visible: cRow.index > 0; width: parent.width; height: 1; color: pal.line }
                            ColumnLayout {
                                id: rowCol
                                x: 20; y: 12; width: parent.width - 40 - badges.width - 12
                                spacing: 3
                                Label { text: cRow.modelData.name; color: pal.text; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                                Repeater {
                                    model: [
                                        { platform: "Wii U", filter: "wiiu", note: cRow.modelData.wiiu_note },
                                        { platform: "Cemu", filter: "cemu", note: cRow.modelData.cemu_note }
                                    ]
                                    Label {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        text: modelData.platform + " · " + modelData.note
                                        color: pal.muted; font.pixelSize: 13; wrapMode: Text.WordWrap
                                        visible: modelData.note.length > 0 && (compatPage.platformFilter === "all" || compatPage.platformFilter === modelData.filter)
                                    }
                                }
                            }
                            Column {
                                id: badges
                                anchors.right: parent.right; anchors.rightMargin: 20; y: 12
                                spacing: 6
                                Badge { text: "Wii U: " + stTr(cRow.modelData.wiiu_status); tone: statusTone(cRow.modelData.wiiu_status); anchors.right: parent.right }
                                Badge { text: "Cemu: " + stTr(cRow.modelData.cemu_status); tone: statusTone(cRow.modelData.cemu_status); anchors.right: parent.right }
                            }
                        }
                    }
                }
            }

            // ---------------- settings
            Page {
                id: settingsPage
                anchors.fill: parent
                visible: win.page === "settings"
                Header { title: tr("Settings") }
                UpdateCard { }
                Panel {
                    title: tr("Your files")
                    sub: tr("They stay on this PC. The Builder never shows or keeps keys.")
                    enabled: !win.busy
                    Btn { compact: true; tone: "ghost"; text: tr("Setup wizard"); onClicked: extras.openWizard() }
                    SRow {
                        title: tr("3DS keys"); sub: tr(app.keysText); dot: app.keysOk ? "ok" : app.keysNeeded ? "bad" : "idle"; mono: app.keysOk
                        Btn { compact: true; tone: "ghost"; text: tr("What is this?"); accessibleName: "Info: 3DS keys"; onClicked: app.explain("keys") }
                        Btn { compact: true; text: tr("Folder"); accessibleName: "Choose the 3DS keys folder"; onClicked: app.chooseKeys() }
                    }
                    SRow {
                        title: "Wii U otp.bin"; sub: tr(app.otpText); dot: app.otpOk ? "ok" : "bad"; mono: app.otpOk
                        Btn { compact: true; tone: "ghost"; text: tr("What is this?"); accessibleName: "Info: otp.bin"; onClicked: app.explain("otp") }
                        Btn { compact: true; text: tr("File"); accessibleName: "Choose otp.bin"; onClicked: app.chooseOtp() }
                    }
                    SRow {
                        title: tr("3DS system files"); sub: tr(app.sysText); dot: app.sysOk ? "ok" : "bad"
                        Btn { compact: true; tone: "ghost"; text: tr("What is this?"); accessibleName: "Info: 3DS system files"; onClicked: app.explain("system") }
                        Btn { compact: true; text: tr("Folder"); accessibleName: "Choose the 3DS system files folder"; onClicked: app.chooseSystem() }
                    }
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: win.narrow ? 1 : 2
                    columnSpacing: 18
                    rowSpacing: 18
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("Language")
                        sub: tr("Follows Windows unless you choose one. Texts without a translation stay English.")
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Btn {
                                compact: true; tone: "chip"; role: Accessible.RadioButton
                                text: tr("System") + " (" + (app.uiLanguages.find(l => l.code === app.systemLanguage) || { name: "English" }).name + ")"
                                accessibleName: "Follow Windows' language"
                                selected: app.uiLanguage === "system"
                                onClicked: app.setLanguage("system")
                            }
                            Repeater {
                                model: app.uiLanguages
                                Btn {
                                    required property var modelData
                                    compact: true; tone: "chip"; role: Accessible.RadioButton
                                    text: modelData.name
                                    selected: app.uiLanguage === modelData.code
                                    onClicked: app.setLanguage(modelData.code)
                                }
                            }
                        }
                    }
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("Graphics")
                        sub: tr("If the window stays white or flickers on a PC, another way of drawing helps. A window that draws nothing starts again in the next way by itself.")
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Btn { compact: true; tone: "chip"; role: Accessible.RadioButton; text: tr("Automatic"); accessibleName: tr("Draw with Direct3D"); selected: (app.graphicsPending || app.graphicsMode) === "auto"; onClicked: app.setGraphics("auto") }
                            Btn { compact: true; tone: "chip"; role: Accessible.RadioButton; text: "OpenGL"; accessibleName: tr("Draw with OpenGL"); selected: (app.graphicsPending || app.graphicsMode) === "opengl"; onClicked: app.setGraphics("opengl") }
                            Btn { compact: true; tone: "chip"; role: Accessible.RadioButton; text: tr("Safe"); accessibleName: tr("Draw without the graphics card's help"); selected: (app.graphicsPending || app.graphicsMode) === "software"; onClicked: app.setGraphics("software") }
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: app.graphicsPending.length > 0
                            text: tr("Takes effect when the Builder starts again.")
                            color: pal.accentText; font.pixelSize: 12; font.weight: Font.Bold; wrapMode: Text.WordWrap
                        }
                        SRow {
                            title: tr("Light effects"); sub: tr("No blur, shadows or drifting colour: easier on a slow or troublesome graphics card")
                            Toggle { on: app.liteGraphics; accessibleName: tr("Light effects"); enabled: app.graphicsMode !== "software"; onToggled: (on) => app.setLite(on) }
                        }
                        Row {
                            spacing: 8
                            Btn { compact: true; text: tr("Restart now"); accessibleName: tr("Start the Builder again"); visible: app.graphicsPending.length > 0; enabled: !win.busy; onClicked: app.restartApp() }
                            Btn { compact: true; text: tr("Open the log"); accessibleName: tr("Show window.log, to send with a report"); onClicked: app.openLog() }
                        }
                    }
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("Sound")
                        sub: tr("A click for what you press, and calm music behind the window. Both are made by the Builder itself.")
                        SRow {
                            line: false
                            title: tr("Clicks and chimes")
                            Toggle { on: app.soundFx; accessibleName: tr("Clicks and chimes"); onToggled: (on) => app.setSoundFx(on) }
                        }
                        Slider {
                            Layout.fillWidth: true
                            visible: app.soundFx
                            from: 0; to: 100; stepSize: 5
                            value: app.fxVolume
                            Accessible.name: tr("Volume of the clicks")
                            onMoved: app.setFxVolume(value)
                        }
                        SRow {
                            title: tr("Background music")
                            Toggle { on: app.soundMusic; accessibleName: tr("Background music"); onToggled: (on) => app.setSoundMusic(on) }
                        }
                        Slider {
                            Layout.fillWidth: true
                            visible: app.soundMusic
                            from: 0; to: 100; stepSize: 5
                            value: app.musicVolume
                            Accessible.name: tr("Volume of the music")
                            onMoved: app.setMusicVolume(value)
                        }
                    }
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("Appearance")
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Btn { compact: true; tone: "chip"; role: Accessible.RadioButton; text: tr("System"); accessibleName: "System theme"; selected: app.themeMode === "system"; onClicked: app.setThemeMode("system") }
                            Btn { compact: true; tone: "chip"; role: Accessible.RadioButton; text: tr("Light"); accessibleName: "Light theme"; selected: app.themeMode === "light"; onClicked: app.setThemeMode("light") }
                            Btn { compact: true; tone: "chip"; role: Accessible.RadioButton; text: tr("Dark"); accessibleName: "Dark theme"; selected: app.themeMode === "dark"; onClicked: app.setThemeMode("dark") }
                        }
                        Label { text: tr("Colour theme"); color: pal.muted; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: win.themes
                                Rectangle {
                                    id: swatch
                                    required property var modelData
                                    readonly property bool chosen: app.colorTheme === modelData.id
                                    width: swatchRow.implicitWidth + 24; height: 40; radius: 20
                                    color: chosen ? pal.navActive : pal.glass
                                    border.color: chosen ? pal.ring2 : pal.glassLine; border.width: chosen ? 2 : 1
                                    Row {
                                        id: swatchRow
                                        anchors.centerIn: parent; spacing: 8
                                        Rectangle {
                                            width: 22; height: 22; radius: 11; anchors.verticalCenter: parent.verticalCenter
                                            gradient: Gradient {
                                                orientation: Gradient.Horizontal
                                                GradientStop { position: 0; color: themeColor(swatch.modelData.id, "ring1") }
                                                GradientStop { position: 1; color: themeColor(swatch.modelData.id, "ring2") }
                                            }
                                        }
                                        Label { text: tr(swatch.modelData.name); color: pal.text; font.pixelSize: 13; font.weight: swatch.chosen ? Font.Bold : Font.Normal; anchors.verticalCenter: parent.verticalCenter }
                                    }
                                    Hit { name: tr(swatch.modelData.name); role: Accessible.RadioButton; checked: swatch.chosen; ringRadius: 20; onActivated: app.setColorTheme(swatch.modelData.id) }
                                }
                            }
                        }
                        SRow {
                            title: tr("Notify me when a build ends"); sub: tr("A Windows notification, when the window isn't in front")
                            Toggle { on: app.notify; accessibleName: tr("Notify me when a build ends"); onToggled: (on) => app.setNotify(on) }
                        }
                        SRow {
                            title: tr("Simple window"); sub: tr("A plain window with tabs and buttons")
                            Btn { compact: true; text: tr("Switch"); accessibleName: "Switch to the simple window"; enabled: !app.building; onClicked: app.setLayout("simple") }
                        }
                    }
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("Art and sound")
                        SRow {
                            line: false
                            title: tr("Banners and icons")
                            sub: app.artKeySet ? tr("From SteamGridDB, with your key. GameTDB's covers fill in where it has nothing.")
                                               : tr("Covers from GameTDB. With a free SteamGridDB key (steamgriddb.com, Preferences, API) each game gets a wide banner.")
                            Btn { compact: true; text: app.artKeySet ? tr("Key") : tr("Add key"); accessibleName: "SteamGridDB key"; onClicked: app.setArtKey() }
                        }
                        SRow {
                            title: tr("Game art beside the GamePad's screens")
                            sub: tr("Every game without a bezel of its own gets one made from its art, in place of black")
                            Toggle { on: app.autoBezel; accessibleName: tr("Game art beside the GamePad's screens"); onToggled: (on) => app.setAutoBezel(on) }
                        }
                        SRow {
                            title: tr("Default start-up sound")
                            sub: app.soundSet ? tr("Plays while a game starts") : tr("None: games start silently")
                            dot: app.soundSet ? "ok" : "idle"
                            Btn { compact: true; text: tr("Choose WAV"); accessibleName: "Choose the default start-up sound"; onClicked: app.chooseSound() }
                            Btn { compact: true; text: tr("Remove"); accessibleName: "Remove the default start-up sound"; tone: "danger"; visible: app.soundSet; onClicked: app.removeSound() }
                        }
                    }
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("In-game menu")
                        SRow {
                            line: false
                            title: tr("Overlay on the TV and GamePad"); sub: app.gameMenu ? tr("In the games you build") : tr("Left out of the games you build")
                            Toggle { on: app.gameMenu; accessibleName: "In-game menu"; onToggled: (on) => app.setGameMenu(on) }
                        }
                        SRow {
                            visible: app.gameMenu
                            enabled: !win.busy
                            title: tr("Shortcut")
                            sub: app.menuShortcut ? tr("Press both buttons together. Applies to new builds.") : tr("Default: click the left stick.")
                        }
                        OverlayShortcut { visible: app.gameMenu; enabled: !win.busy; builder: app }
                        SRow {
                            title: tr("Menu style"); visible: app.gameMenu
                            sub: app.menuStyle === "vc" ? tr("Virtual Console: the Wii U's DS Virtual Console menu, from your own copy")
                                 : app.menuStyle === "classic" ? tr("Classic") : tr("New")
                            Btn { compact: true; text: tr("New"); onClicked: app.setMenuStyle("new") }
                            Btn { compact: true; text: tr("Classic"); onClicked: app.setMenuStyle("classic") }
                            Btn { compact: true; text: tr("Virtual Console"); onClicked: app.setMenuStyle("vc") }
                        }
                        SRow {
                            title: tr("DS Virtual Console game"); visible: app.gameMenu && app.menuStyle === "vc"
                            sub: app.vcMenuText
                            dot: app.vcMenuReady ? "ok" : "bad"
                            Btn { compact: true; text: tr("Folder"); enabled: !win.busy; accessibleName: "Choose a DS Virtual Console game's content folder"; onClicked: app.chooseVcMenu() }
                        }
                        Image {  // what the menu looks like, drawn from the player's own copy (vcmenu.preview)
                            visible: app.gameMenu && app.menuStyle === "vc" && app.vcMenuPreview !== ""
                            source: app.vcMenuPreview
                            Layout.fillWidth: true
                            Layout.maximumWidth: 480
                            Layout.preferredHeight: width * 9 / 16
                            fillMode: Image.PreserveAspectFit
                            smooth: true; mipmap: true; asynchronous: true; cache: false
                            Accessible.name: "What the Virtual Console menu looks like"
                        }
                        SRow {
                            title: tr("Online Play")
                            Btn { compact: true; text: tr("Set up SD card"); enabled: !win.busy; onClicked: app.configureOnline() }
                        }
                    }
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("Wii U on the network")
                        sub: tr("Games can go straight to the Wii U's SD card. On the Wii U: Aroma with the ftpiiu plugin on (L + D-Pad Down + Minus opens the plugin menu). Its address is shown there.")
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            TextField {
                                id: wiiuField
                                width: 170; height: 32
                                text: app.wiiuAddress
                                placeholderText: "192.168.1.23"
                                Accessible.name: tr("The Wii U's address")
                                color: pal.text; placeholderTextColor: pal.muted
                                background: Rectangle { radius: 8; color: pal.panel2; border.color: parent.activeFocus ? pal.accent : pal.line }
                                onEditingFinished: app.setWiiuAddress(text)
                            }
                            Btn { compact: true; text: tr("Test"); accessibleName: tr("Test the connection to the Wii U"); onClicked: { app.setWiiuAddress(wiiuField.text); app.testWiiu() } }
                            Btn { compact: true; text: tr("Get logs"); accessibleName: tr("Fetch the games' logs and crash reports from the Wii U"); onClicked: { app.setWiiuAddress(wiiuField.text); app.fetchWiiuLogs() } }
                        }
                        Label { visible: app.wiiuState.length > 0; Layout.fillWidth: true; text: tr(app.wiiuState); color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap }
                    }
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("Storage")
                        SRow {
                            line: false
                            title: tr("Build folder"); sub: app.buildText
                            Btn { compact: true; text: tr("Folder"); accessibleName: "Choose a folder for building games"; enabled: !app.building; onClicked: app.chooseBuild() }
                            Btn { compact: true; text: tr("Default"); accessibleName: "Build in the usual folder"; visible: app.buildCustom; enabled: !app.building; onClicked: app.defaultBuild() }
                        }
                    }
                    Panel {
                        Layout.alignment: Qt.AlignTop
                        title: tr("Updates")
                        SRow {
                            id: updatesRow
                            readonly property string st: app.updateState
                            line: false
                            title: app.releaseTag ? "3Dii U Builder " + app.version : tr("A test build")
                            sub: st === "checking" ? tr("Checking...") : st === "none" ? tr("Up to date.")
                                : st === "downloading" || st === "unpacking" ? tr("The update is downloading.")
                                : st === "ready" || st === "restarting" ? tr("The update is ready.")
                                : ["available", "failed"].indexOf(st) >= 0 ? tr("An update is out.") : ""
                            Btn { compact: true; text: tr("Check for updates"); enabled: app.updateState !== "checking"; onClicked: app.checkUpdate() }
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: app.updateSetAside
                            text: tr("An update didn't start on this PC before and was set aside. Check for updates to try it again.")
                            color: pal.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                        }
                        Btn { compact: true; tone: "ghost"; text: tr("About and licences"); onClicked: app.about() }
                    }
                }
            }

            // ---------------- help
            Page {
                id: helpPage
                anchors.fill: parent
                visible: win.page === "help"
                property string query: ""
                Header {
                    title: tr("Help")
                    sub: app.faq.length ? tr("Questions and answers. Click one to open it.") : tr("No questions and answers came with this copy of the builder.")
                    TextField {
                        width: 240; height: 40
                        placeholderText: tr("Search help")
                        Accessible.name: tr("Search help")
                        color: pal.text; placeholderTextColor: pal.muted
                        background: Rectangle { radius: 9; color: pal.panel; border.color: parent.activeFocus ? pal.accent : pal.line }
                        onTextChanged: helpPage.query = text
                    }
                }
                LogsPanel { visible: !helpPage.query }
                Panel {
                    padding: 0
                    Repeater {
                        model: app.faq
                        ColumnLayout {
                            id: qa
                            required property var modelData
                            required property int index
                            readonly property bool open: win.openFaq === index
                            readonly property bool matches: !helpPage.query || (modelData.q + " " + modelData.a).toLowerCase().indexOf(helpPage.query.toLowerCase()) >= 0
                            visible: matches
                            Layout.fillWidth: true
                            spacing: 0
                            Item {
                                Layout.fillWidth: true
                                implicitHeight: Math.max(52, ql.implicitHeight + 24)
                                Rectangle { visible: qa.index > 0; width: parent.width; height: 1; color: pal.line }
                                Label { id: ql; x: 20; width: parent.width - 70; anchors.verticalCenter: parent.verticalCenter; text: qa.modelData.q; color: pal.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
                                Label { anchors.right: parent.right; anchors.rightMargin: 20; anchors.verticalCenter: parent.verticalCenter; text: qa.open ? "−" : "+"; color: pal.muted; font.pixelSize: 20 }
                                Hit { name: qa.modelData.q; description: qa.open ? qa.modelData.a : ""; onActivated: win.openFaq = qa.open ? -1 : qa.index }
                            }
                            Label {
                                visible: qa.open
                                Layout.fillWidth: true
                                Layout.leftMargin: 20; Layout.rightMargin: 20; Layout.bottomMargin: 16
                                text: qa.modelData.a; color: pal.muted; font.pixelSize: 14; wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
                Row {
                    spacing: 8
                    Btn { compact: true; tone: "ghost"; text: tr("About and licences"); accessibleName: "About and licences (Help)"; onClicked: app.about() }
                }
            }
        }

        // files dropped anywhere on the window
        DropArea {
            anchors.fill: parent
            enabled: !win.busy
            onDropped: (drop) => { app.dropFiles(drop.urls.map(u => u.toString())); if (app.hasGame && win.page !== "builds") win.page = "game" }
            Rectangle {
                anchors.fill: parent
                visible: parent.containsDrag
                color: "transparent"
                border.color: pal.accent
                border.width: 4
                Rectangle {
                    anchors.centerIn: parent
                    width: dropLab.implicitWidth + 40; height: 56; radius: 28
                    color: pal.accent
                    Label { id: dropLab; anchors.centerIn: parent; text: tr("Drop to add"); color: pal.onAccent; font.pixelSize: 16; font.weight: Font.DemiBold }
                }
            }
        }
    }

    // ---------------------------------------------------------------- the window's own cards (as the C# window's Extras.cs): the setup wizard,
    // "How did it play?" (App.reportPlay, a filled-in playtest on GitHub) and a build's end. The Builder's questions still come on top.
    Item {
        id: extras
        anchors.fill: parent
        visible: mode !== ""
        property string mode: ""  // "", "wizard", "report", "news", "gamenews" or "ended"
        property int step: 0
        readonly property var steps: ["welcome", "keys", "otp", "system", "dest", "done"]
        property int index: 0
        property string name: ""
        property string result: ""
        property string on: "wiiu"  // "wiiu", "cemu" or "both" (App.reportPlay)
        function playedOn(w) { return on === w || on === "both" }
        function togglePlayedOn(w) {  // either or both; never neither
            const other = w === "wiiu" ? "cemu" : "wiiu"
            if (playedOn(w)) { if (playedOn(other)) on = other }
            else on = playedOn(other) ? "both" : w
        }
        property bool ok: true
        function openWizard() { step = 0; mode = "wizard" }
        function endWizard() { app.setSetupDone(true); mode = "" }
        function openNews() { if (mode === "") mode = "news" }
        function openGameNews() { if (mode === "" || mode === "ended") mode = "gamenews" }
        function endNews() { app.newsSeen(); mode = "" }
        function openReport(i, n) { index = i; name = n; result = ""; on = "wiiu"; notes.text = ""; mode = "report" }
        function ended(built, n) {
            if (mode === "wizard" || mode === "report") return
            ok = built; name = n; mode = "ended"
            endTimer.restart()
        }
        Timer { id: endTimer; interval: 15000; onTriggered: if (extras.mode === "ended") extras.mode = "" }
        Rectangle {
            anchors.fill: parent
            visible: extras.mode !== "ended"
            color: pal.dim
            MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (wheel) => wheel.accepted = true }
        }
        Rectangle {
            id: extrasCard
            width: extras.mode === "ended" ? 380 : Math.min(660, parent.width - 48)
            height: Math.min(parent.height - 48, cardCol.implicitHeight + 48)
            x: extras.mode === "ended" ? parent.width - width - 24 : (parent.width - width) / 2
            y: extras.mode === "ended" ? parent.height - height - 24 : (parent.height - height) / 2
            radius: 22
            color: { const c = Qt.color(pal.panel); return Qt.rgba(c.r, c.g, c.b, 1) }  // a card over the page: nothing shows through its text
            border.color: pal.line
            clip: true
            ColumnLayout {
                id: cardCol
                x: 24; y: 24; width: extrasCard.width - 48
                spacing: 12
                // the wizard's dots: where in it you are
                Row {
                    visible: extras.mode === "wizard"
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 8
                    Repeater {
                        model: extras.steps.length
                        Rectangle {
                            required property int index
                            width: index === extras.step ? 28 : 10; height: 10; radius: 5
                            color: index === extras.step ? pal.ring2 : index < extras.step ? pal.accent : pal.track
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: extras.mode === "ended" ? Text.AlignLeft : Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: pal.text; font.family: T.display; font.weight: Font.Black
                    font.pixelSize: extras.mode === "ended" ? 18 : 26
                    text: {
                        const st = extras.steps[extras.step]
                        if (extras.mode === "report") return tr("How did it play?")
                        if (extras.mode === "news") return tr("What's new")
                        if (extras.mode === "gamenews") return tr("What's new for your games")
                        if (extras.mode === "ended") return extras.ok ? tr("Ready to install!") : tr("The build stopped")
                        return st === "welcome" ? tr("Welcome to 3Dii U Builder!") : st === "keys" ? tr("3DS keys") : st === "otp" ? "Wii U otp.bin"
                             : st === "system" ? tr("3DS system files") : st === "dest" ? tr("Where should your games go?")
                             : win.missingFiles ? tr("Almost there") : tr("You're ready!")
                    }
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: extras.mode === "ended" ? Text.AlignLeft : Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: extras.mode === "wizard" ? pal.muted : pal.accentText
                    font.pixelSize: extras.mode === "wizard" ? 14 : 15
                    font.weight: extras.mode === "wizard" ? Font.Normal : Font.DemiBold
                    text: {
                        const st = extras.steps[extras.step]
                        if (extras.mode === "news") return "3Dii U Builder " + app.version
                        if (extras.mode === "gamenews") return tr("An older Builder built these games. This is what a new build gives them. Back up your saves before you replace an installed game.")
                        if (extras.mode !== "wizard") return extras.name
                        return st === "welcome" ? tr("It turns your own 3DS games into Wii U games. First it needs a few files from your own consoles: this takes about five minutes, once.")
                             : st === "keys" ? tr("boot9.bin from your own 3DS opens encrypted game dumps. Decrypted dumps don't need it, so you can skip this step.")
                             : st === "otp" ? tr("A small file from your own Wii U: the game is packed with a key from it so your console installs it.")
                             : st === "system" ? tr("The 3DS font and the parts Miis are drawn from. Games need them, and a game dump doesn't have them.")
                             : st === "dest" ? tr("Straight onto your Wii U's SD card, or a folder on this PC. You can change it for each game later.")
                             : win.missingFiles ? tr("Some files are still missing. You can add them later under Settings, Your files.")
                             : tr("Everything a build needs is here. Add your first game and press Build It!")
                    }
                }
                // ---- the wizard's steps
                SRow {
                    id: wizFile
                    visible: extras.mode === "wizard" && ["keys", "otp", "system"].indexOf(extras.steps[extras.step]) >= 0
                    line: false
                    readonly property string st: extras.steps[extras.step]
                    readonly property bool found: st === "keys" ? app.keysOk : st === "otp" ? app.otpOk : app.sysOk
                    title: found ? tr("Found") : tr("Not found yet")
                    sub: !found ? "" : st === "keys" ? app.keysText : st === "otp" ? app.otpText : tr(app.sysText)
                    dot: found ? "ok" : "idle"
                    Btn { compact: true; tone: "ghost"; text: tr("What is this?"); onClicked: app.explain(wizFile.st) }
                    Btn {
                        compact: true; tone: "primary"
                        text: wizFile.st === "otp" ? tr("Choose file") : tr("Choose folder")
                        onClicked: wizFile.st === "keys" ? app.chooseKeys() : wizFile.st === "otp" ? app.chooseOtp() : app.chooseSystem()
                    }
                }
                ColumnLayout {
                    visible: extras.mode === "wizard" && extras.steps[extras.step] === "dest"
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: extras.mode === "wizard" ? app.cards : []
                        Btn {
                            required property var modelData
                            Layout.fillWidth: true
                            tone: "chip"; selected: app.target === "card" && !!modelData.chosen
                            text: tr("SD card") + "  " + modelData.label
                            onClicked: app.pickCard(modelData.path)
                        }
                    }
                    Btn { Layout.fillWidth: true; tone: "chip"; selected: app.target === "folder"; text: tr("A folder on this PC") + (app.target === "folder" ? ": " + app.destText : ""); onClicked: app.chooseFolder() }
                    Btn { Layout.alignment: Qt.AlignHCenter; compact: true; tone: "ghost"; text: tr("Look again for SD cards"); onClicked: app.refreshCards() }
                }
                Column {
                    visible: extras.mode === "wizard" && extras.steps[extras.step] === "done"
                    Layout.fillWidth: true
                    spacing: 6
                    Badge { text: "Wii U otp.bin"; tone: app.otpOk ? "ok" : "idle" }
                    Badge { text: tr("3DS system files"); tone: app.sysOk ? "ok" : "idle" }
                    Badge { text: tr("3DS keys"); tone: app.keysOk || !app.keysNeeded ? "ok" : "idle" }
                }
                // ---- what's new: a list that scrolls in a short window
                ScrollView {
                    visible: extras.mode === "news"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(newsCol.implicitHeight, extras.height - 260)
                    contentWidth: availableWidth
                    clip: true
                    Column {
                        id: newsCol
                        width: parent.width
                        spacing: 12
                        Repeater {
                            model: extras.mode === "news" ? app.news : []
                            Column {
                                required property var modelData
                                width: newsCol.width - 12
                                spacing: 2
                                Label { width: parent.width; wrapMode: Text.WordWrap; text: tr(modelData.title); color: pal.text; font.pixelSize: 15; font.weight: Font.Bold }
                                Label { width: parent.width; wrapMode: Text.WordWrap; text: tr(modelData.text); color: pal.muted; font.pixelSize: 13 }
                            }
                        }
                    }
                }
                // ---- what's new for your games: what a new build gives each game an older Builder built (game_news.py)
                ScrollView {
                    visible: extras.mode === "gamenews"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(gameNewsCol.implicitHeight, extras.height - 280)
                    contentWidth: availableWidth
                    clip: true
                    Column {
                        id: gameNewsCol
                        width: parent.width
                        spacing: 16
                        Repeater {
                            model: extras.mode === "gamenews" ? app.gameNews : []
                            RowLayout {
                                id: gameNewsRow
                                required property var modelData
                                width: gameNewsCol.width - 12
                                spacing: 12
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: gameNewsRow.modelData.name; color: pal.text; font.pixelSize: 15; font.weight: Font.Bold }
                                    Label {
                                        Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: 12; font.weight: Font.DemiBold
                                        color: gameNewsRow.modelData.worth ? pal.accentText : pal.muted
                                        text: (gameNewsRow.modelData.worth ? tr("Worth building again") : tr("Only if you use this"))
                                              + (gameNewsRow.modelData.built ? "  ·  " + gameNewsRow.modelData.built + " → " + app.version : "")
                                    }
                                    Repeater {
                                        model: gameNewsRow.modelData.changes
                                        Label { required property string modelData; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: "•  " + tr(modelData); color: pal.muted; font.pixelSize: 13 }
                                    }
                                }
                                Btn {
                                    Layout.alignment: Qt.AlignTop
                                    compact: true; tone: gameNewsRow.modelData.worth ? "primary" : "secondary"
                                    text: tr("Rebuild")
                                    accessibleName: tr("Rebuild") + " " + gameNewsRow.modelData.name
                                    enabled: !win.busy && !win.missingFiles
                                    onClicked: { const path = gameNewsRow.modelData.path; extras.mode = ""; app.rebuildGame(path) }
                                }
                            }
                        }
                    }
                }
                // ---- how did it play?
                RowLayout {
                    visible: extras.mode === "report"
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: [{ id: "great", label: tr("Plays great"), tone: "ok" }, { id: "issues", label: tr("Plays, with issues"), tone: "warn" },
                                { id: "broken", label: tr("Doesn't work"), tone: "bad" }]
                        Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: 64
                            radius: 18
                            color: modelData.tone === "ok" ? pal.okBg : modelData.tone === "warn" ? pal.warnBg : pal.dangerBg
                            border.color: extras.result === modelData.id ? pal.ring2 : "transparent"; border.width: 3
                            Label {
                                anchors.centerIn: parent; width: parent.width - 16
                                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                                text: modelData.label; font.pixelSize: 14; font.weight: Font.Bold
                                color: modelData.tone === "ok" ? pal.okFg : modelData.tone === "warn" ? pal.warnFg : pal.dangerFg
                            }
                            Hit { name: modelData.label; role: Accessible.RadioButton; checked: extras.result === modelData.id; ringRadius: 18; onActivated: extras.result = modelData.id }
                        }
                    }
                }
                Flow {
                    visible: extras.mode === "report"
                    Layout.fillWidth: true
                    spacing: 6
                    Label { text: tr("Played on"); color: pal.muted; font.pixelSize: 13; font.weight: Font.DemiBold; height: 34; verticalAlignment: Text.AlignVCenter }
                    Btn { compact: true; tone: "chip"; text: "Wii U"; selected: extras.playedOn("wiiu"); onClicked: extras.togglePlayedOn("wiiu") }
                    Btn { compact: true; tone: "chip"; text: "Cemu"; selected: extras.playedOn("cemu"); onClicked: extras.togglePlayedOn("cemu") }
                }
                Label { visible: extras.mode === "report"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: pal.muted; font.pixelSize: 13; text: tr("Anything worth knowing? Frame rate, a scene that broke, Wii U or Cemu.") }
                TextArea {
                    id: notes
                    visible: extras.mode === "report"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 90
                    wrapMode: TextEdit.Wrap
                    color: pal.text
                    font.pixelSize: 13
                    background: Rectangle { radius: 12; color: pal.panel2; border.color: notes.activeFocus ? pal.ring2 : pal.line }
                }
                Label {
                    visible: extras.mode === "report"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: pal.muted; font.pixelSize: 12
                    text: tr("This opens a filled-in report on GitHub. You check it there and send it yourself.") + " " + tr("Once the team approves it, the compatibility list in every Builder is updated.")
                }
                // ---- the buttons
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    spacing: 8
                    Btn {
                        visible: extras.mode === "wizard" || extras.mode === "report"
                        text: extras.mode === "report" ? tr("Cancel") : extras.step > 0 ? tr("Back") : tr("Skip")
                        tone: extras.mode === "wizard" && extras.step === 0 ? "ghost" : "secondary"
                        onClicked: extras.mode === "report" ? extras.mode = "" : extras.step > 0 ? extras.step-- : extras.endWizard()
                    }
                    Btn { visible: extras.mode === "ended"; compact: true; tone: "ghost"; text: "✕"; accessibleName: tr("Close"); onClicked: extras.mode = "" }
                    Item { Layout.fillWidth: true }
                    Btn {
                        visible: extras.mode === "ended" && extras.ok
                        compact: true; text: tr("How did it play?")
                        onClicked: extras.openReport(0, extras.name)
                    }
                    Btn {
                        visible: extras.mode === "ended"
                        compact: true; tone: "primary"
                        text: extras.ok ? tr("Open folder") : tr("Show details")
                        onClicked: { if (extras.ok) app.openHistoryFolder(0); else { win.showLog = true; win.page = "builds" } extras.mode = "" }
                    }
                    Btn { visible: extras.mode === "news" && app.gameNews.length > 0; text: tr("What's new for your games"); onClicked: { extras.endNews(); extras.openGameNews() } }
                    Btn { visible: extras.mode === "news"; tone: "primary"; text: tr("Got it"); onClicked: extras.endNews() }
                    Btn { visible: extras.mode === "gamenews"; text: tr("Close"); onClicked: extras.mode = "" }
                    Btn {
                        visible: extras.mode === "report"
                        tone: "primary"; text: tr("Open on GitHub")
                        enabled: extras.result !== ""
                        onClicked: { app.reportPlay(extras.index, extras.result, notes.text, extras.on); extras.mode = "" }
                    }
                    Btn {
                        visible: extras.mode === "wizard"
                        tone: "primary"
                        text: extras.steps[extras.step] === "welcome" ? tr("Let's go") : extras.steps[extras.step] !== "done" ? tr("Next")
                              : win.missingFiles ? tr("Close") : tr("Add your first game")
                        onClicked: {
                            if (extras.steps[extras.step] !== "done") { extras.step++; app.playSound("page"); return }
                            extras.endWizard()
                            if (!win.missingFiles) { app.chooseGame(); if (app.hasGame) win.page = "game" }
                        }
                    }
                }
            }
        }
    }
    Shortcut { sequence: "Escape"; enabled: extras.visible && !dialogLayer.visible; onActivated: extras.mode === "wizard" ? extras.endWizard() : extras.mode === "news" ? extras.endNews() : extras.mode = "" }

    // ---------------------------------------------------------------- a question or a message, over the dimmed window
    Item {
        id: dialogLayer
        objectName: "dialog"  // test_window.py looks for it
        anchors.fill: parent
        visible: !!app.dialog
        onDChanged: if (app.dialog) Qt.callLater(yesPill.focusIn)  // each question, not just the first, starts on yes
        readonly property var d: app.dialog || ({ title: "", message: "", yes: "OK", no: "", tone: "info" })
        Rectangle {
            anchors.fill: parent
            color: pal.dim
            MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (wheel) => wheel.accepted = true }
        }
        Rectangle {
            id: ask
            width: Math.min(620, parent.width - 48)
            // never more than 80% of the window: a long message scrolls and the buttons stay in sight
            height: Math.min(parent.height * 0.8, askTitle.implicitHeight + message.implicitHeight + 120)
            anchors.centerIn: parent
            radius: 18
            color: { const c = Qt.color(pal.panel); return Qt.rgba(c.r, c.g, c.b, 1) }  // a card over the page: nothing shows through its text
            border.color: pal.line
            Rectangle {
                x: 24; y: 28; width: 10; height: 10; radius: 5
                color: dialogLayer.d.tone === "warn" || dialogLayer.d.tone === "error" ? pal.red : pal.accent
            }
            Label {
                id: askTitle
                x: 44; y: 20; width: ask.width - 68
                text: dialogLayer.d.title; color: pal.text; font.family: T.display; font.pixelSize: 20; font.weight: Font.DemiBold; wrapMode: Text.WordWrap
            }
            Flickable {
                id: msgView
                x: 24; y: askTitle.y + askTitle.height + 12; width: ask.width - 40
                height: ask.height - y - 76
                contentHeight: message.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: msgView.contentHeight > msgView.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
                Label { id: message; width: msgView.width - 16; text: dialogLayer.d.message; color: pal.muted; font.pixelSize: 14; wrapMode: Text.Wrap }
            }
            Row {
                anchors.right: parent.right; anchors.rightMargin: 20
                anchors.bottom: parent.bottom; anchors.bottomMargin: 18
                spacing: 8
                Btn { id: noPill; visible: dialogLayer.d.no.length > 0; text: dialogLayer.d.no; onClicked: app.answer(false) }
                Btn { id: yesPill; text: dialogLayer.d.yes; tone: "primary"; onClicked: app.answer(true) }
            }
        }
    }

    Shortcut { sequences: [StandardKey.Open]; enabled: !win.blocked && !win.busy; onActivated: { app.chooseGame(); if (app.hasGame) win.page = "game" } }
    Shortcut { sequence: "F1"; enabled: !win.blocked; onActivated: win.page = "help" }
    Shortcut { sequences: ["Return", "Enter"]; enabled: dialogLayer.visible && !noPill.hasFocus; onActivated: app.answer(true) }
    Shortcut { sequence: "Escape"; enabled: win.blocked; onActivated: app.answer(false) }
}

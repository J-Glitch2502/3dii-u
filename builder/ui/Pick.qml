// A dropdown as the C# window draws its own (cswindow/Styles.cs): a pill of glass with a thin arrow, ringed in the ring's colours while open,
// its list a rounded card with the chosen line in the accent. Colours from the window's palette (Main.qml's pal, with its colour theme).
import QtQuick
import QtQuick.Controls.Basic

ComboBox {
    id: pick
    // the simple window (Simple.qml, through OverlayShortcut.qml) has a palette of other names: the modern window's colours there
    readonly property var pal: ApplicationWindow.window && ApplicationWindow.window.pal && ApplicationWindow.window.pal.glass
                               ? ApplicationWindow.window.pal : app.dark ? T.modern.dark : T.modern.light
    implicitWidth: 200
    implicitHeight: 34
    font.pixelSize: 13
    font.weight: Font.DemiBold
    hoverEnabled: true
    opacity: enabled ? 1 : 0.45

    background: Rectangle {
        radius: height / 2
        color: pick.hovered || pick.popup.visible ? pick.pal.glassStrong : pick.pal.glass
        border.width: pick.popup.visible || pick.visualFocus ? 2.5 : 1.5
        border.color: pick.popup.visible || pick.visualFocus ? pick.pal.ring2 : pick.pal.glassLine
    }

    contentItem: Text {
        leftPadding: 14
        rightPadding: 34
        text: pick.displayText
        font: pick.font
        color: pick.pal.text
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Canvas {  // a thin chevron, as the C# window's Path
        id: arrow
        x: pick.width - width - 14
        y: (pick.height - height) / 2 + 1
        width: 10
        height: 6
        contextType: "2d"
        property color stroke: pick.pal.muted || "#56636f"
        onStrokeChanged: requestPaint()
        onPaint: {
            const c = getContext("2d")
            c.reset()
            c.lineWidth = 1.8
            c.lineCap = "round"
            c.lineJoin = "round"
            c.strokeStyle = stroke
            c.beginPath()
            c.moveTo(1, 1)
            c.lineTo(width / 2, height - 1)
            c.lineTo(width - 1, 1)
            c.stroke()
        }
    }

    delegate: ItemDelegate {
        id: line
        required property var modelData
        required property int index
        width: ListView.view ? ListView.view.width : pick.width
        height: 32
        hoverEnabled: true
        highlighted: pick.highlightedIndex === index
        contentItem: Text {
            leftPadding: 4
            text: line.modelData
            color: pick.currentIndex === line.index ? pick.pal.accentText : pick.pal.text
            font.pixelSize: 13
            font.weight: pick.currentIndex === line.index ? Font.Bold : Font.Normal
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 9
            color: line.highlighted || line.hovered ? pick.pal.navActive : "transparent"
        }
    }

    popup: Popup {
        y: pick.height + 4
        width: Math.max(pick.width, 160)
        implicitHeight: Math.min(contentItem.implicitHeight + 10, 320)
        padding: 5
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: pick.popup.visible ? pick.delegateModel : null
            currentIndex: pick.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator { }
        }
        background: Rectangle {
            radius: 14
            color: app.dark ? "#1b242d" : "#ffffff"
            border.color: pick.pal.line
            border.width: 1
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts
import Trainingsplaner
import TrainingsplanerStyle as Styles

// One training session in the week grid. Click or Enter to edit, Delete
// to remove, arrow keys to move to the neighbouring session, right click
// or the menu key for more.
Rectangle {
    id: cell

    property var session: null
    property int sessionNumber: 1
    property bool today: false
    // A narrow column for a day without sessions: no session number, the
    // "+" always shown
    property bool narrow: false
    // Shown for comparison (the week before): no "+", no keys, a click
    // only asks to go there
    property bool readOnly: false
    // Shown in the session panel
    property bool selected: false
    // The exercise the panel's Erfassung TÜ edits: its lines are marked,
    // the others faded (0: none)
    property int highlightExercise: 0
    signal clicked()
    signal deleteRequested()
    signal moveRequested(int days, int sessions)
    signal copyRequested()
    signal pasteRequested()
    // exercise: the weight exercise under the pointer, 0 for none
    signal menuRequested(int exercise, real x, real y)
    // A weight exercise line was clicked: edit that exercise for the week
    signal exerciseClicked(int exercise)
    // A filled session dragged to another place in the week, with the
    // pointer in the cell's coordinates; ended(copy) with Ctrl held
    signal dragStarted()
    signal dragMoved(real x, real y)
    signal dragEnded(real x, real y, bool copy)
    // Being dragged, and a place it may be dropped on
    property bool dragged: false
    property bool dropTarget: false

    // The drag starts from the cell or from one of its lines, once the
    // pointer has moved past the system's drag distance; the click that
    // ends it opens nothing
    property point pressPoint
    property bool dragging: false
    property bool dragEndedClick: false
    function dragPress(item, m) {
        pressPoint = item.mapToItem(cell, m.x, m.y)
        dragging = false
        dragEndedClick = false
    }
    function dragMove(item, m) {
        if (!filled || readOnly || !(m.buttons & Qt.LeftButton))
            return
        const p = item.mapToItem(cell, m.x, m.y)
        if (!dragging && Math.hypot(p.x - pressPoint.x, p.y - pressPoint.y) > Qt.styleHints.startDragDistance) {
            dragging = true
            dragStarted()
        }
        if (dragging)
            dragMoved(p.x, p.y)
    }
    function dragRelease(item, m) {
        if (!dragging)
            return
        const p = item.mapToItem(cell, m.x, m.y)
        dragging = false
        dragEndedClick = true
        dragEnded(p.x, p.y, (m.modifiers & Qt.ControlModifier) !== 0)
    }

    readonly property bool filled: session !== null

    Styles.StyleCascade {
        id: _cellStyle
        base: [CellStyle.base]
        overrides: [cell.today ? CellStyle.today : null, cell.selected ? CellStyle.selected : null,
                    cell.activeFocus ? CellStyle.focus : null]
        state: hover.hovered ? Styles.StyleState.Hover : Styles.StyleState.Idle
    }
    Styles.StyleCascade {
        id: _numberStyle
        parentCascade: _cellStyle
        part: Styles.StylePart.Label
    }
    Styles.StyleCascade {
        id: _plusStyle
        parentCascade: _cellStyle
        part: Styles.StylePart.Icon
    }
    Styles.StyleCascade {
        id: _lineStyle
        parentCascade: _cellStyle
        part: Styles.StylePart.Indicator
    }

    // Faded while it is being dragged
    opacity: dragged ? 0.4 : 1
    radius: _cellStyle.radius.value
    color: _cellStyle.background
    border.color: _cellStyle.border.color
    border.width: _cellStyle.border.width
    clip: true

    // The whole cell, lines included: the cell's MouseArea loses the hover
    // to a line's MouseArea, which made the background flicker between lines
    HoverHandler {
        id: hover
    }

    activeFocusOnTab: !readOnly
    Keys.onReturnPressed: cell.clicked()
    Keys.onEnterPressed: cell.clicked()
    Keys.onSpacePressed: cell.clicked()
    Keys.onDeletePressed: if (cell.filled) cell.deleteRequested()
    Keys.onPressed: (event) => {
        if (event.matches(StandardKey.Copy))
            cell.copyRequested()
        else if (event.matches(StandardKey.Paste))
            cell.pasteRequested()
        else if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && event.modifiers === Qt.ShiftModifier))
            cell.menuRequested(0, 16, 16)
        else
            return
        event.accepted = true
    }
    Keys.onLeftPressed: (event) => { if (event.modifiers === Qt.NoModifier) cell.moveRequested(-1, 0); else event.accepted = false }
    Keys.onRightPressed: (event) => { if (event.modifiers === Qt.NoModifier) cell.moveRequested(1, 0); else event.accepted = false }
    Keys.onUpPressed: (event) => { if (event.modifiers === Qt.NoModifier) cell.moveRequested(0, -1); else event.accepted = false }
    Keys.onDownPressed: (event) => { if (event.modifiers === Qt.NoModifier) cell.moveRequested(0, 1); else event.accepted = false }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: cell.dragging ? Qt.ClosedHandCursor : Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        // The grid's sideways scrolling does not take over a drag
        preventStealing: true
        onPressed: (mouseEvent) => cell.dragPress(mouse, mouseEvent)
        onPositionChanged: (mouseEvent) => cell.dragMove(mouse, mouseEvent)
        onReleased: (mouseEvent) => cell.dragRelease(mouse, mouseEvent)
        onClicked: (mouseEvent) => {
            if (cell.dragEndedClick)
                return
            if (cell.readOnly) {
                if (mouseEvent.button === Qt.LeftButton)
                    cell.clicked()
                return
            }
            cell.forceActiveFocus()
            if (mouseEvent.button === Qt.RightButton)
                cell.menuRequested(0, mouseEvent.x, mouseEvent.y)
            else
                cell.clicked()
        }
    }

    Label {
        visible: !cell.narrow
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 4
        text: cell.sessionNumber + ". TE"
        font.pixelSize: 10
        color: _numberStyle.text.color
    }

    IconImage {
        anchors.centerIn: parent
        visible: !cell.filled && !cell.readOnly && (hover.hovered || cell.narrow)
        source: Theme.icon("plus")
        sourceSize: cell.narrow ? Qt.size(20, 20) : Qt.size(28, 28)
        color: _plusStyle.icon.color
        opacity: cell.narrow && !hover.hovered ? 0.5 : 1
    }

    ColumnLayout {
        id: lines
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 8
        anchors.topMargin: 16
        // No gap between the lines, so the pointer never falls between two
        spacing: 0
        visible: cell.filled

        Repeater {
            model: cell.filled ? cell.session.entries : []
            Item {
                id: line
                required property var modelData
                required property int index
                readonly property bool weights: modelData.kind === 0 && modelData.exercise > 0
                readonly property bool marked: cell.highlightExercise > 0 && weights
                                               && modelData.exercise === cell.highlightExercise
                objectName: "line" + index
                opacity: cell.highlightExercise > 0 && !marked ? 0.35 : 1
                Layout.fillWidth: true
                implicitHeight: lineRow.implicitHeight + 3

                // A line Erfassung TÜ changes
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: height / 2
                    visible: line.marked
                    color: Styles.TokenInterface.semantics.background_accent
                    border.color: Styles.TokenInterface.semantics.primary_default
                    border.width: Styles.Primitives.stroke.thin
                }
                // Outline on hover, like the selected line in the old program
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: height / 2
                    color: "transparent"
                    border.color: _lineStyle.border.color
                    border.width: _lineStyle.border.width
                    visible: line.weights && lineMouse.containsMouse
                }
                MouseArea {
                    id: lineMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: cell.dragging ? Qt.ClosedHandCursor
                                               : line.weights ? Qt.PointingHandCursor : Qt.ArrowCursor
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    preventStealing: true
                    onPressed: (mouseEvent) => cell.dragPress(lineMouse, mouseEvent)
                    onPositionChanged: (mouseEvent) => cell.dragMove(lineMouse, mouseEvent)
                    onReleased: (mouseEvent) => cell.dragRelease(lineMouse, mouseEvent)
                    // Other lines pass clicks on to the cell (open the session)
                    onClicked: (mouseEvent) => {
                        if (cell.dragEndedClick)
                            return
                        if (cell.readOnly) {
                            if (mouseEvent.button === Qt.LeftButton)
                                cell.clicked()
                            return
                        }
                        cell.forceActiveFocus()
                        if (mouseEvent.button === Qt.RightButton) {
                            const p = mapToItem(cell, mouseEvent.x, mouseEvent.y)
                            cell.menuRequested(line.weights ? line.modelData.exercise : 0, p.x, p.y)
                        } else if (line.weights)
                            cell.exerciseClicked(line.modelData.exercise)
                        else
                            cell.clicked()
                    }
                    ToolTip.visible: containsMouse && line.tip !== ""
                    ToolTip.text: line.tip
                    ToolTip.delay: 500
                }
                // "8 Umgruppieren breit – WH 15 · MHG 13 · BW 15 (3/2)"
                readonly property string tip: {
                    const m = modelData
                    if (m.kind === 2)
                        return ""
                    let t = (m.group >= 1 && m.group <= 7 ? "K" + m.group + " · " : m.group >= 8 ? "AMKT · " : "")
                            + m.exercise + "  " + m.name
                    if (m.kind === 0 && m.stats && !m.stats.empty)
                        t += "\nWH " + m.stats.wh + " · MHG " + m.stats.mhg + " · BW " + m.stats.bwText
                             + (m.stats.repsSets ? " (" + m.stats.repsSets + ")" : "")
                             + "\nKlicken: Übung für die ganze Woche bearbeiten"
                    else if (m.text)
                        t += ": " + m.text
                    if (m.note)
                        t += "\nBemerkung: " + m.note
                    return t
                }

                RowLayout {
                id: lineRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                // The complex's colour (K1..K7, grey for 8 and 9)
                Rectangle {
                    objectName: "groupStripe"
                    visible: line.modelData.group > 0
                    implicitWidth: 3
                    implicitHeight: 14
                    radius: 1.5
                    color: Theme.groupColor(line.modelData.group || 0)
                    Layout.rightMargin: -5
                }
                Label {
                    visible: line.modelData.kind !== 2
                    Layout.preferredWidth: 20
                    horizontalAlignment: Text.AlignRight
                    text: line.modelData.exercise
                    font.bold: true
                    font.pixelSize: 13
                    color: _cellStyle.text.color
                }
                Label {
                    Layout.fillWidth: !line.modelData.note
                    text: line.modelData.line
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    font.italic: line.modelData.kind === 2
                    color: _cellStyle.text.color
                }
                // The line's note, after its figures
                Label {
                    objectName: "lineNote"
                    visible: !!line.modelData.note
                    Layout.fillWidth: true
                    text: line.modelData.note || ""
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    font.italic: true
                    color: Styles.TokenInterface.semantics.text_muted
                }
                }
            }
        }
    }

    Label {
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: 4
        // Only where it does not cover the lines (small rows, two weeks)
        visible: cell.filled && cell.session.from !== "" && lines.y + lines.implicitHeight + height + 6 <= cell.height
        text: cell.filled ? cell.session.from + " Uhr" : ""
        font.pixelSize: 11
        color: _cellStyle.text.color
    }

    // The place a dragged session would go: framed and tinted
    Rectangle {
        objectName: "dropMark"
        anchors.fill: parent
        visible: cell.dropTarget
        radius: cell.radius
        color: Styles.TokenInterface.semantics.background_accent
        opacity: 0.6
        border.color: Styles.TokenInterface.semantics.primary_default
        border.width: 2
    }

    ToolTip.visible: !cell.dragging && mouse.containsMouse && (readOnly || (filled ? session.note !== "" : narrow))
    ToolTip.text: readOnly ? "Zu dieser Woche wechseln" : filled ? session.note : sessionNumber + ". TE anlegen"
    ToolTip.delay: 600
}

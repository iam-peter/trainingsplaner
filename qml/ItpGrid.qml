import QtQuick
import TrainingsplanerStyle as Styles
import QtQuick.Controls
import QtQuick.Layouts
import Trainingsplaner

// The week × exercise grid of an ITP or a framework plan (RO).
Item {
    id: grid

    property alias model: itp
    property alias owner: itp.owner
    property alias fromMonday: itp.fromMonday
    property alias weeks: itp.weeks
    property alias exercises: itp.exercises
    property alias mazId: itp.mazId
    property alias averageAllWeeks: itp.averageAllWeeks

    ItpModel { id: itp }

    // Ctrl+Z and Ctrl+Y in a cell where nothing is typed
    signal undoPressed
    signal redoPressed

    // Saves what is typed in the cell being edited and ends the editing:
    // before an undo, whose value the editor's text would overwrite
    function endEditing() {
        const item = table.itemAtCell(table.current)
        if (item && item.editor)
            item.editor.commit()
        table.current = Qt.point(-1, -1)
    }
    // Runs op with the editing ended, and goes on in the same cell
    function keepingCell(op) {
        // The numbers: the point itself would follow table.current
        const column = table.current.x, row = table.current.y
        endEditing()
        op()
        if (visible && column >= 0 && row >= 0)
            table.focusCell(row, column)
    }

    readonly property int cellWidth: 52
    readonly property int rowHeight: 28

    HorizontalHeaderView {
        id: header
        objectName: "itpHeader"
        anchors.left: table.left
        anchors.top: parent.top
        syncView: table
        clip: true
        delegate: Rectangle {
            required property int column
            // Read anew on every reload (percent is notified with it): a
            // reload keeps the headers, and a framework plan shows its
            // values as percent only once it has loaded
            readonly property var info: (itp.percent, itp.columnInfo(column))
            implicitWidth: grid.cellWidth
            implicitHeight: 40
            color: Styles.TokenInterface.semantics.background_default
            border.color: Styles.TokenInterface.semantics.stroke_subtle
            border.width: info.first ? 1 : 0
            ToolTip.visible: headerMouse.containsMouse
            ToolTip.text: info.tip
            MouseArea { id: headerMouse; anchors.fill: parent; hoverEnabled: true }
            Column {
                anchors.centerIn: parent
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: info.first ? info.title : ""
                    font.bold: true
                }
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: info.sub
                    font.pixelSize: 11
                    color: Styles.TokenInterface.semantics.text_muted
                }
            }
        }
    }

    VerticalHeaderView {
        id: rows
        anchors.top: table.top
        anchors.left: parent.left
        syncView: table
        clip: true
        delegate: Rectangle {
            required property int row
            implicitWidth: 90
            implicitHeight: grid.rowHeight
            color: Styles.TokenInterface.semantics.background_default
            Rectangle { // row line, continued by the cells
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: Styles.TokenInterface.semantics.stroke_subtle
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 8
                // The phase letter comes from the MAZ: read anew on reload
                text: (itp.percent, itp.rowLabel(row))
                font.bold: row === itp.weeks
            }
            TapHandler {
                enabled: itp.proposals && row < itp.weeks
                acceptedButtons: Qt.RightButton
                onTapped: (point) => proposalMenu.show(row, -1, point.position.x, point.position.y, parent)
            }
        }
    }

    TableView {
        id: table
        objectName: "itpTable"
        anchors.left: rows.right
        anchors.top: header.bottom
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        model: itp
        columnSpacing: 0
        rowSpacing: 0
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.horizontal: AppScrollBar { id: hbar }
        ScrollBar.vertical: AppScrollBar { id: vbar }
        // The bars beside the cells, not over the last row and column. A
        // fixed room: room that follows each bar would change the other
        // bar's size and so whether it shows (a binding loop); it only
        // shows once the grid scrolls, at its end.
        rightMargin: vbar.width + 4
        bottomMargin: hbar.height + 4
        // All columns alike, Bel. and WK too: the table estimates the room
        // of the columns it has not loaded from the average width, and
        // wider ones made it count room that is not there, so a bar stayed
        // when the window grew
        columnWidthProvider: () => grid.cellWidth

        // The cell being edited; only it has a text field. A field in
        // every cell made each reload of the grid take a quarter second.
        property point current: Qt.point(-1, -1)
        // A Tab into the grid enters its current cell, else the first.
        // Only when the table itself has the focus: it is a focus scope,
        // active too while its editor has the focus
        activeFocusOnTab: true
        onActiveFocusChanged: if (activeFocus && Window.activeFocusItem === table)
                                  focusCell(Math.max(0, current.y), Math.max(0, current.x))

        delegate: Rectangle {
            id: cell
            required property var model
            required property int row
            required property int column
            required property string display
            required property bool average
            // Against the Trainingsmittelkatalog for the athlete's age
            required property string warning
            // The RO's value, what "Vorlage" would make of it
            required property string proposal
            readonly property bool first: itp.columnInfo(column).first
            // K1-7 and K1-5: sums of the complexes, not typed
            readonly property bool readOnly: itp.columnInfo(column).readOnly
            readonly property bool editing: row === table.current.y && column === table.current.x
            readonly property Item editor: editorLoader.item
            implicitHeight: grid.rowHeight
            color: average ? Styles.TokenInterface.semantics.background_muted
                           : readOnly ? Styles.TokenInterface.semantics.background_default
                                      : Styles.TokenInterface.semantics.background_elevated
            // The grid: a line below and to the right of every cell, a
            // stronger one before each exercise
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: Styles.TokenInterface.semantics.stroke_subtle
            }
            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: Styles.TokenInterface.semantics.stroke_subtle
            }
            Rectangle {
                visible: cell.first
                width: 1
                height: parent.height
                color: Styles.TokenInterface.semantics.stroke_subtle
            }
            // The number, and the editor over it: up to the cell's own
            // lines (below, right, and left before an exercise), not a
            // pixel short of the line above
            Item {
                id: area
                anchors.fill: parent
                anchors.bottomMargin: 1
                anchors.rightMargin: 1
                anchors.leftMargin: cell.first ? 1 : 0
            }
            Text {
                anchors.fill: area
                visible: !cell.editing
                // An empty cell shows the RO's proposal, grey and slanted
                readonly property bool proposed: cell.display === "" && cell.proposal !== ""
                text: proposed ? cell.proposal : cell.display
                font.italic: proposed
                font.bold: cell.average || cell.warning !== ""
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                color: cell.warning !== "" ? Styles.TokenInterface.semantics.danger_default
                       : proposed ? Styles.TokenInterface.semantics.text_muted
                                  : Styles.TokenInterface.semantics.text_default
            }
            HoverHandler {
                id: hover
                enabled: cell.warning !== ""
            }
            ToolTip.visible: hover.hovered && cell.warning !== ""
            ToolTip.text: cell.warning
            ToolTip.delay: 300
            TapHandler {
                enabled: !cell.average && !cell.editing && !cell.readOnly
                onTapped: table.focusCell(cell.row, cell.column)
            }
            TapHandler {
                enabled: itp.proposals && !cell.average
                acceptedButtons: Qt.RightButton
                onTapped: (point) => proposalMenu.show(cell.row, cell.readOnly ? -1 : cell.column,
                                                       point.position.x, point.position.y, cell)
            }
            Loader {
                id: editorLoader
                anchors.fill: area
                active: cell.editing && !cell.average
                sourceComponent: editorComponent
            }
            // Scrolled out, the cell is used for another one: what was
            // typed is saved first
            TableView.onPooled: if (editor) editor.commit()

            Component {
                id: editorComponent
                TextField {
                    text: cell.display
                    placeholderText: cell.proposal
                    horizontalAlignment: TextInput.AlignHCenter
                    // Without the focus (a click outside the grid) it looks like
                    // the other cells; a Tab into the grid comes back here
                    background: Rectangle {
                        color: parent.activeFocus ? Styles.TokenInterface.semantics.background_elevated : "transparent"
                        border.color: parent.activeFocus ? Styles.TokenInterface.semantics.primary_default : "transparent"
                    }
                    // WK-Lage: free text; Bel.: h, m, g (or a number); else numbers
                    validator: {
                        const title = itp.columnInfo(cell.column).title
                        return title === "WK" ? null : title === "Bel." ? loadValidator
                             : title === "MHG" || title === "BW" ? kgValidator : intValidator
                    }
                    function commit() {
                        if (text !== cell.display)
                            cell.model.edit = text
                    }
                    onEditingFinished: commit()
                    // While something is typed, Ctrl+Z is the field's own
                    Keys.onPressed: (event) => {
                        if (text !== cell.display)
                            return
                        if (event.matches(StandardKey.Undo)) {
                            event.accepted = true
                            grid.undoPressed()
                        } else if (event.matches(StandardKey.Redo)
                                   || (event.key === Qt.Key_Y && event.modifiers === Qt.ControlModifier)) {
                            event.accepted = true
                            grid.redoPressed()
                        }
                    }
                    Keys.onUpPressed: table.focusCell(cell.row - 1, cell.column)
                    Keys.onDownPressed: table.focusCell(cell.row + 1, cell.column)
                    // Left and right move the cursor inside the number first,
                    // then on to the next cell (a cell is entered all selected)
                    Keys.onLeftPressed: (event) => {
                        if (selectedText === text || cursorPosition === 0)
                            table.focusCell(cell.row, cell.column - 1)
                        else
                            event.accepted = false
                    }
                    Keys.onRightPressed: (event) => {
                        if (selectedText === text || cursorPosition === text.length)
                            table.focusCell(cell.row, cell.column + 1)
                        else
                            event.accepted = false
                    }
                    // Ctrl+Enter takes the RO's proposal (and with BW its
                    // reps and sets)
                    Keys.onReturnPressed: (event) => {
                        if ((event.modifiers & Qt.ControlModifier) && cell.proposal !== "") {
                            // Taken, the field shows it, so leaving it
                            // saves nothing else
                            itp.takeProposal(cell.row, cell.column)
                            // (bound: in the last week the field stays,
                            // and has to follow what changes there later)
                            text = Qt.binding(() => cell.display)
                        } else {
                            commit()
                        }
                        table.focusCell(cell.row + 1, cell.column)
                    }
                    // Tab goes on along the row, then to the next week's
                    // first cell; past the last cell it leaves the grid.
                    // Columns not typed (the sums, Tr.-Wo.) are passed.
                    Keys.onTabPressed: (event) => {
                        const next = table.editable(cell.column + 1, 1)
                        if (next < table.columns)
                            table.focusCell(cell.row, next)
                        else if (cell.row + 1 < itp.weeks)
                            table.focusCell(cell.row + 1, table.editable(0, 1))
                        else
                            event.accepted = false
                    }
                    Keys.onBacktabPressed: (event) => {
                        const before = table.editable(cell.column - 1, -1)
                        if (before >= 0)
                            table.focusCell(cell.row, before)
                        else if (cell.row > 0)
                            table.focusCell(cell.row - 1, table.editable(table.columns - 1, -1))
                        else
                            event.accepted = false
                    }
                }
            }
        }

        // The first column from c on, in the direction of step, that is
        // typed into; past the end when there is none
        function editable(c, step) {
            while (c >= 0 && c < columns && itp.columnInfo(c).readOnly)
                c += step
            return c
        }

        function focusCell(r, c) {
            // Past the sums, in the direction of the move (a move within
            // the row; to another row from its first or last cell)
            const step = r === current.y && c < current.x ? -1 : 1
            while (c >= 0 && c < columns && itp.columnInfo(c).readOnly)
                c += step
            if (r < 0 || r >= itp.weeks || c < 0 || c >= columns)
                return
            const before = itemAtCell(current)
            if (before && before.editor)
                before.editor.commit()
            current = Qt.point(c, r)
            positionViewAtCell(Qt.point(c, r), TableView.Contain)
            Qt.callLater(() => {
                const item = itemAtCell(Qt.point(c, r))
                if (item && item.editor) {
                    item.editor.forceActiveFocus()
                    item.editor.selectAll()
                }
            })
        }
    }

    // Right click in an ITP of a MAZ: the RO's proposal for the cell, or
    // for the whole week
    Menu {
        id: proposalMenu
        objectName: "proposalMenu"
        property int row: -1
        property int column: -1
        readonly property string proposal: column >= 0 && opened ? itp.data(itp.index(row, column), proposalRole) : ""
        readonly property string current: column >= 0 && opened ? itp.data(itp.index(row, column), Qt.DisplayRole) : ""
        readonly property int proposalRole: Qt.UserRole + 6

        function show(r, c, x, y, item) {
            // What is typed is saved, and the editing ends: a taken value
            // would otherwise be overwritten by the editor's old text
            grid.endEditing()
            row = r
            column = c
            popup(item, x, y)
        }

        KeyMenuItem {
            objectName: "takeProposal"
            visible: proposalMenu.column >= 0
            height: visible ? implicitHeight : 0
            text: proposalMenu.proposal !== "" ? "Vorschlag der RO übernehmen: " + proposalMenu.proposal
                                               : "Kein Vorschlag der RO"
            keys: "Strg+Eingabe"
            enabled: proposalMenu.proposal !== "" && proposalMenu.proposal !== proposalMenu.current
            onTriggered: itp.takeProposal(proposalMenu.row, proposalMenu.column)
        }
        MenuItem {
            objectName: "takeWeek"
            text: "Woche " + (proposalMenu.row >= 0 ? itp.rowLabel(proposalMenu.row).split(" ")[0] : "")
                  + " aus der RO übernehmen"
            onTriggered: itp.takeWeek(proposalMenu.row)
        }
    }

    KgValidator { id: kgValidator }
    IntValidator { id: intValidator; bottom: 0; top: 9999 }
    RegularExpressionValidator {
        id: loadValidator
        regularExpression: /^[hmgHMG]?$|^\d{0,2}$/
    }

    Label {
        anchors.centerIn: parent
        visible: itp.weeks === 0 || itp.owner === ""
        text: "Bitte Sportler und Zeitraum wählen."
        color: Styles.TokenInterface.semantics.text_muted
    }
}

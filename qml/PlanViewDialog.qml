import QtQuick
import TrainingsplanerStyle as Styles
import QtQuick.Controls
import QtQuick.Layouts
import Trainingsplaner

// The ITP or RO as a table ("Ansicht" in the old program), to look at, to
// print and to save: the weeks with the targets of the grid's exercises,
// or of all planned ones, the phases' averages and the note.
AppDialog {
    id: dialog

    property string owner
    property string mazId
    property string fromMonday
    property int weeks: 0
    property var exercises: []
    readonly property bool framework: owner.startsWith("#")

    function show() { open() }

    title: framework ? "Rahmenorientierung – Ansicht" : "Individueller Trainingsplan – Ansicht"
    width: parent ? Math.min(parent.width - 40, 1200) : 1100
    height: parent ? Math.min(parent.height - 40, 860) : 800
    standardButtons: Dialog.Close

    contentItem: ColumnLayout {
        spacing: 8
        RowLayout {
            spacing: 8
            CheckBox {
                id: allBox
                objectName: "planViewAll"
                text: "alle geplanten Übungen"
                ToolTip.visible: hovered
                ToolTip.text: "Nicht nur die Übungen, die das Raster gerade zeigt"
            }
            Item { Layout.fillWidth: true }
            IconButton {
                iconName: "copy"
                text: "Kopieren"
                toolTip: "Die Tabellen für eine Tabellenkalkulation kopieren"
                enabled: view.hasReport
                onClicked: view.copyTables()
            }
            IconButton {
                iconName: "printer"
                text: "Drucken"
                enabled: view.hasReport
                onClicked: view.printReport()
            }
            IconButton {
                iconName: "file-down"
                text: "Speichern unter"
                toolTip: "Als PDF oder als CSV für eine Tabellenkalkulation"
                enabled: view.hasReport
                onClicked: view.saveAs()
            }
        }
        ReportView {
            id: view
            objectName: "planView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            request: dialog.visible && dialog.owner !== ""
                     ? { owner: dialog.owner, mazId: dialog.mazId, from: dialog.fromMonday, weeks: dialog.weeks,
                         exercises: allBox.checked ? Plan.exerciseSets.reduce((all, s) => all.concat(s.exercises), [])
                                                   : dialog.exercises }
                     : null
            build: (p) => Plan.planReport(p)
            emptyText: "Bitte Sportler und Zeitraum wählen."
        }
    }
}

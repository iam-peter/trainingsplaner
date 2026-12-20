import QtQuick
import TrainingsplanerStyle as Styles
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Trainingsplaner

// Data export in the old program's file format: everything, the changes
// since a point in time, or one athlete's weeks.
AppDialog {
    id: dialog
    title: "Daten exportieren"
    width: 560

    property string summary
    // "07.03.2026 18:30", "" without one
    property string last

    onAboutToShow: {
        summary = ""
        last = Store.lastExport()
        if (last !== "") {
            sinceDate.text = last.split(" ")[0]
            sinceTime.text = last.split(" ")[1]
        } else {
            sinceDate.text = Store.formatDate(Store.today())
            sinceTime.text = "00:00"
        }
        const monday = Store.mondayOf(Store.today())
        fromWeek.text = Store.weekLabel(Store.addWeeks(monday, -3))
        toWeek.text = Store.weekLabel(monday)
        if (athleteBox.currentIndex < 0 && Store.athletes.length > 0)
            athleteBox.currentIndex = 0
    }

    contentItem: DialogScroll {
        ColumnLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 8

            RadioButton { id: modeAll; text: "Alle Daten"; checked: true }

            RadioButton { id: modeSince; text: "Änderungen seit" }
            RowLayout {
                spacing: 8
                Layout.leftMargin: 24
                enabled: modeSince.checked
                DateField { id: sinceDate }
                TimeField { id: sinceTime; objectName: "sinceTime" }
                Label {
                    text: dialog.last !== "" ? "letzter vollständiger Stand: " + dialog.last
                                             : "noch kein vollständiger Export"
                    color: Styles.TokenInterface.semantics.text_muted
                    font.pixelSize: 11
                }
            }

            RadioButton { id: modeAthlete; text: "Trainingswochen eines Sportlers" }
            RowLayout {
                spacing: 8
                Layout.leftMargin: 24
                enabled: modeAthlete.checked
                ComboBox {
                    id: athleteBox
                    implicitWidth: 200
                    model: Store.athletes
                    textRole: "displayName"
                    valueRole: "id"
                }
                Label { text: "von" }
                WeekField { id: fromWeek }
                Label { text: "bis" }
                WeekField { id: toWeek }
                RangeLink { from: fromWeek; to: toWeek; kind: "week" }
            }

            Label {
                Layout.fillWidth: true
                Layout.topMargin: 8
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: Styles.TokenInterface.semantics.text_muted
                text: "Die Datei lässt sich auf einem anderen Rechner über das Hantel-Menü › „Importieren“ einlesen. Gelöschte Einträge werden dabei ebenfalls entfernt."
            }

            Label {
                Layout.fillWidth: true
                visible: dialog.summary !== ""
                text: dialog.summary
                wrapMode: Text.Wrap
            }
        }
    }

    footer: DialogButtonBox {
        Button {
            text: "Schließen"
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            onClicked: dialog.close()
        }
        IconButton {
            iconName: "file-down"
            text: "Exportieren"
            highlighted: true
            DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
            onClicked: {
                saveDialog.selectedFile = Store.suggestedExportUrl()
                saveDialog.open()
            }
        }
    }

    FileDialog {
        id: saveDialog
        title: "Export speichern"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "bak"
        nameFilters: ["Datensicherung (*.bak)"]
        onAccepted: {
            const mode = modeSince.checked ? "since" : modeAthlete.checked ? "athlete" : "all"
            dialog.summary = Store.exportBak(selectedFile, mode, sinceDate.text, sinceTime.time,
                                            athleteBox.currentValue || "", fromWeek.text, toWeek.text)
            dialog.last = Store.lastExport()
        }
    }
}

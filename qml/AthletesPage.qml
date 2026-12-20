import QtQuick
import TrainingsplanerStyle as Styles
import QtQuick.Controls
import QtQuick.Layouts
import Trainingsplaner

Page {
    id: page

    property string selectedId
    property bool dirty: false
    // Saving without a name: the field says so until one is typed
    property bool nameMissing: false
    // Why the last save failed, "" when it did not; the edits stay
    property string error
    readonly property bool saveFailed: error !== ""
    // Shown first when the page is built, if there; else the first athlete
    property string startId

    signal openWeekPlan(string athleteId)

    // Without the focus when the page follows a change from elsewhere
    function select(id, focus = true) {
        selectedId = id
        nameMissing = false
        error = ""
        const a = Store.athletes.find(x => x.id === id)
        lastNameField.text = a ? a.lastName : ""
        firstNameField.text = a ? a.firstName : ""
        maleButton.checked = !a || a.sex === 0
        // A bool, also without an athlete: "undefined" stopped this function
        // here, and a new athlete kept the last one's other fields
        femaleButton.checked = !!a && a.sex === 1
        bornField.text = a ? a.born : ""
        // One line; numbers typed on several lines before stand side by side
        phoneField.text = a ? a.phone.trim().replace(/\s*\n\s*/g, ", ") : ""
        addressField.text = a ? a.address : ""
        const attrs = a ? a.attributes : ({})
        for (let i = 0; i < attributeRepeater.count; ++i) {
            const item = attributeRepeater.itemAt(i)
            item.value = attrs[item.art] || ""
        }
        ageLabel.text = a && a.age >= 0 ? a.age + " Jahre" + (a.etappe ? " · Etappe " + a.etappe : "") : ""
        ageLabel.etappeText = a ? a.etappeText : ""
        dirty = false
        if (focus)
            lastNameField.forceActiveFocus()
    }

    // The attribute as stored now, its other fields as they are
    function showAttribute(art) {
        const a = Store.athletes.find(x => x.id === selectedId)
        const wasDirty = dirty
        for (let i = 0; a && i < attributeRepeater.count; ++i) {
            const item = attributeRepeater.itemAt(i)
            if (item.art === art)
                item.value = a.attributes[art] || ""
        }
        dirty = wasDirty
    }

    function save() {
        if (lastNameField.text.trim() === "") {
            nameMissing = true
            lastNameField.forceActiveFocus()
            return
        }
        // A date that is no date is not saved as none
        if (!bornValid) {
            bornField.forceActiveFocus()
            return
        }
        const id = Store.saveAthlete({
            id: selectedId,
            lastName: lastNameField.text,
            firstName: firstNameField.text,
            sex: femaleButton.checked ? 1 : 0,
            born: bornField.text,
            phone: phoneField.text,
            address: addressField.text
        })
        if (id === "") {
            error = Store.saveError()
            return
        }
        // Stored from here on: saving again must not add another one
        selectedId = id
        const values = {}
        for (let i = 0; i < attributeRepeater.count; ++i) {
            const item = attributeRepeater.itemAt(i)
            values[item.art] = item.value
        }
        if (Store.setAthleteAttributes(id, values))
            select(id)
        else
            error = Store.saveError()
    }

    // Before another athlete is shown: what was edited is saved, as the
    // session panel does. False when it cannot be (no name, a date that
    // is none); the form then stays and says why.
    function leave() {
        if (dirty)
            save()
        return !dirty
    }

    Shortcut {
        sequences: [StandardKey.Save]
        enabled: page.visible && page.dirty && DialogStack.open === 0
        onActivated: page.save()
    }

    // The athletes matching the search field
    readonly property var shown: {
        const q = searchField.text.trim().toLowerCase()
        return q === "" ? Store.athletes : Store.athletes.filter(a => a.displayName.toLowerCase().indexOf(q) >= 0)
    }

    function askRemove(id) {
        const a = Store.athletes.find(x => x.id === id)
        if (!a)
            return
        deleteConfirm.athleteId = id
        deleteConfirm.name = a.displayName
        deleteConfirm.sessions = Store.sessionCount(id)
        deleteConfirm.open()
    }

    readonly property bool bornValid: bornField.text.trim() === "" || Store.parseDate(bornField.text) !== ""

    // Like every page, so switching pages does not shift the content
    header: AppToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8
            SearchField {
                id: searchField
                objectName: "searchField"
                Layout.preferredWidth: 220
                placeholderText: "Sportler suchen"
            }
            Label {
                Layout.leftMargin: 8
                text: page.shown.length === Store.athletes.length
                      ? (Store.athletes.length === 1 ? "1 Sportler" : Store.athletes.length + " Sportler")
                      : page.shown.length + " von " + Store.athletes.length + " Sportlern"
                color: Styles.TokenInterface.semantics.text_muted
            }
            Item { Layout.fillWidth: true }
            // The athletes shown as a list: birth date, AK, Kader, Verein,
            // class and bests
            IconButton {
                objectName: "copyAthleteList"
                iconName: "copy"
                text: "Kopieren"
                enabled: page.shown.length > 0
                toolTip: "Die Sportlerliste für eine Tabellenkalkulation kopieren"
                onClicked: Analysis.copyReport(page.listReport())
            }
            IconButton {
                objectName: "printAthleteList"
                iconName: "printer"
                text: "Drucken"
                enabled: page.shown.length > 0
                toolTip: "Die angezeigten Sportler als Liste drucken"
                onClicked: Analysis.printReport(page.listReport())
            }
        }
    }

    // The list of the athletes shown, as a report
    function listReport() {
        return Store.athleteListReport(shown.map(a => a.id))
    }

    RowLayout {
        anchors.fill: parent
        // Lined up with the toolbar above (8 px from the window edge)
        anchors.margins: 8
        spacing: 8

        ListPanel {
            objectName: "athleteList"
            Layout.preferredWidth: 280
            Layout.fillHeight: true
            model: page.shown
            emptyText: Store.athletes.length === 0 ? "Noch keine Sportler." : "Niemand gefunden."
            addText: "Neuer Sportler"
            addIcon: "user-plus"
            onAddClicked: if (page.leave()) page.select("")
            delegate: ListRow {
                id: athleteRow
                required property var modelData
                text: modelData.displayName
                highlighted: modelData.id === page.selectedId
                deleteToolTip: "Sportler löschen"
                onClicked: if (page.leave()) page.select(modelData.id)
                onDeleteRequested: page.askRemove(modelData.id)
                // Under the name what tells a group apart: AK, Kader, Verein
                readonly property string details: {
                    const parts = []
                    if (modelData.ageClass > 0)
                        parts.push("AK " + modelData.ageClass)
                    const attrs = modelData.attributes || {}
                    for (const art of ["Kader", "Verein"])
                        if (attrs[art])
                            parts.push(attrs[art])
                    return parts.join("  ·  ")
                }
                contentItem: ColumnLayout {
                    spacing: 0
                    Label { text: modelData.displayName; elide: Text.ElideRight; Layout.fillWidth: true }
                    Label {
                        objectName: "athleteDetails"
                        visible: text !== ""
                        text: athleteRow.details
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                        font.pixelSize: 11
                        color: Styles.TokenInterface.semantics.text_muted
                    }
                }
            }
        }

        FormPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            title: page.selectedId === "" ? "Neuer Sportler" : "Sportler bearbeiten"

            Item {}
            RowLayout {
                spacing: 8
                RadioButton { id: maleButton; text: "Mann"; checked: true; onToggled: page.dirty = true }
                RadioButton { id: femaleButton; text: "Frau"; onToggled: page.dirty = true }
            }

            Label { text: "Name*:" }
            TextField {
                id: lastNameField
                objectName: "lastNameField"
                Layout.fillWidth: true
                Layout.maximumWidth: Theme.fieldWidth
                error: page.nameMissing
                onTextEdited: {
                    page.dirty = true
                    if (text.trim() !== "")
                        page.nameMissing = false
                }
            }
            Item { visible: page.nameMissing; implicitWidth: 1 }
            Label {
                objectName: "nameMissing"
                visible: page.nameMissing
                text: "Bitte einen Namen eingeben."
                color: Styles.TokenInterface.semantics.danger_default
                font.pixelSize: 12
            }

            Label { text: "Vorname:" }
            TextField {
                id: firstNameField
                Layout.fillWidth: true
                Layout.maximumWidth: Theme.fieldWidth
                onTextEdited: page.dirty = true
            }

            Label { text: "geb.:" }
            RowLayout {
                spacing: 8
                DateField {
                    id: bornField
                    onTextEdited: page.dirty = true
                    error: !page.bornValid
                }
                Label {
                    visible: !page.bornValid
                    text: "Datum ungültig"
                    color: Styles.TokenInterface.semantics.danger_default
                }
                // The age and the training stage of this year (AGA, GLT,
                // ABT, AST, HLT), which the tip spells out
                Label {
                    id: ageLabel
                    objectName: "ageLabel"
                    property string etappeText
                    visible: page.bornValid
                    color: Styles.TokenInterface.semantics.text_muted
                    HoverHandler { id: ageHover }
                    ToolTip.visible: ageHover.hovered && etappeText !== ""
                    ToolTip.text: "Trainingsetappe " + etappeText
                }
            }

            Label { text: "Telefon:" }
            TextField {
                id: phoneField
                objectName: "phoneField"
                Layout.fillWidth: true
                Layout.maximumWidth: Theme.fieldWidth
                onTextEdited: page.dirty = true
            }

            Label { text: "Adresse:"; Layout.alignment: Qt.AlignTop }
            TextArea {
                id: addressField
                Layout.fillWidth: true
                Layout.maximumWidth: Theme.fieldWidth
                Layout.preferredHeight: 80
                wrapMode: TextEdit.Wrap
                onTextChanged: if (activeFocus) page.dirty = true
            }

            Label { text: "Zugehörigkeit:"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 8 }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                GridLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 2 * Theme.fieldWidth
                    columns: 2
                    columnSpacing: 16
                    rowSpacing: 4
                    Repeater {
                        id: attributeRepeater
                        model: Store.attributeNames
                        ColumnLayout {
                            id: attribute
                            required property string modelData
                            readonly property string art: modelData
                            property string value
                            Layout.fillWidth: true
                            spacing: 0
                            Label { text: attribute.art + ":"; font.pixelSize: 11; color: Styles.TokenInterface.semantics.text_muted }
                            RowLayout {
                                spacing: 4
                                ComboBox {
                                    objectName: "attr_" + attribute.art
                                    Layout.fillWidth: true
                                    editable: true
                                    model: Store.attributeValues(attribute.art)
                                    editText: attribute.value
                                    onEditTextChanged: {
                                        if (editText !== attribute.value) {
                                            attribute.value = editText
                                            page.dirty = true
                                        }
                                    }
                                }
                                IconToolButton {
                                    // As in the old program: edit the values
                                    // with their time ranges
                                    iconName: "square-pen"
                                    toolTip: "Erfassung " + attribute.art + " (mit Zeiträumen)"
                                    enabled: page.selectedId !== ""
                                    onClicked: historyDialog.edit(page.selectedId, attribute.art)
                                }
                            }
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Styles.TokenInterface.semantics.text_muted
                    text: "Geänderte Zugehörigkeiten gelten ab heute; der Verlauf bleibt erhalten."
                }
            }

            Label {
                objectName: "saveError"
                Layout.fillWidth: true
                visible: page.error !== ""
                wrapMode: Text.Wrap
                text: page.error
                color: Styles.TokenInterface.semantics.danger_default
            }

            buttons: [
                IconButton {
                    iconName: page.selectedId === "" ? "user-plus" : "save"
                    text: page.selectedId === "" ? "Hinzufügen" : "Speichern"
                    highlighted: true
                    // Enabled while something is to save: a click on it says
                    // what is missing instead of doing nothing
                    objectName: "saveAthlete"
                    enabled: page.dirty || page.selectedId === ""
                    onClicked: page.save()
                },
                IconButton {
                    iconName: "calendar-days"
                    text: "Wochenplan öffnen"
                    enabled: page.selectedId !== ""
                    onClicked: if (page.leave()) page.openWeekPlan(page.selectedId)
                },
                Label {
                    text: "* Pflichtfeld"
                    font.pixelSize: 11
                    color: Styles.TokenInterface.semantics.text_muted
                },
                Item { Layout.fillWidth: true },
                Label {
                    objectName: "saveNote"
                    visible: page.dirty
                    text: "Wird beim Wechsel gespeichert"
                    font.pixelSize: 11
                    color: Styles.TokenInterface.semantics.text_muted
                }
            ]
        }
    }

    AttributeHistoryDialog {
        id: historyDialog
        objectName: "historyDialog"
        // Only this attribute: the form's other fields may hold edits
        onChanged: page.showAttribute(art)
    }

    AppDialog {
        id: deleteConfirm
        property string athleteId
        property string name
        property int sessions: 0
        title: "Sportler löschen?"
        standardButtons: Dialog.Yes | Dialog.No
        Label {
            text: deleteConfirm.name + " wird gelöscht"
                  + (deleteConfirm.sessions > 0
                     ? ",\nzusammen mit " + deleteConfirm.sessions + " Trainingseinheiten." : ".")
                  + "\nDas kann nicht rückgängig gemacht werden."
        }
        onAccepted: {
            const wasSelected = deleteConfirm.athleteId === page.selectedId
            Store.removeAthlete(deleteConfirm.athleteId)
            if (wasSelected)
                page.select("")
        }
    }

    // Another project or an import: the form shows what is stored there
    // now. Left as it was, the next save would write the other project's
    // athlete into this one, or the values from before over the import.
    Connections {
        target: Store
        function onDataReplaced() {
            const list = Store.athletes
            page.select(list.some(a => a.id === page.selectedId) ? page.selectedId
                        : list.length > 0 ? list[0].id : "", false)
        }
    }

    Component.onCompleted: {
        if (startId !== "" && Store.athletes.some(a => a.id === startId))
            select(startId)
        else if (Store.athletes.length > 0)
            select(Store.athletes[0].id)
    }
}

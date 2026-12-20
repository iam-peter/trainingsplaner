import QtQuick
import TrainingsplanerStyle as Styles
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Trainingsplaner

// Macrocycles (MAZ): dates and phases, and the athletes with their targets.
RowLayout {
    id: pane

    property string mazId
    property bool dirty: false
    property string error
    // The field the error is about ("name", "from", "to", "buildUp",
    // "peak"); the message then stands under its row
    property string errorField
    // Typing in that field puts it right
    function edited(field) {
        dirty = true
        if (errorField === field) {
            error = ""
            errorField = ""
        }
    }
    property var athletes: []

    signal openFramework(string mazId)

    // A new MAZ from a template of the RTK (Plan.rtkTemplates), null for
    // none: it gives the name, the weeks and the phases from "von" on, and
    // with "Hinzufügen" its Rahmenorientierung
    property var template: null

    // The texts the template chosen before gave: another one replaces them,
    // what the coach typed stays
    property var templateTexts: ["", "", ""]

    function applyTemplate() {
        const t = template
        if (!t)
            return
        const texts = ["RTK " + t.key, t.key, "Rahmenorientierung der RTK 2019, " + t.key]
        ;[nameField, shortField, noteField].forEach((field, i) => {
            if (field.text.trim() === "" || field.text === templateTexts[i])
                field.text = texts[i]
        })
        templateTexts = texts
        if (fromField.monday === "")
            fromField.text = Store.weekLabel(Store.mondayOf(Store.today()))
        const week = n => Store.weekLabel(Store.addWeeks(fromField.monday, n))
        toField.text = week(t.weeks - 1)
        // U13 has no phases, U20's the RTK leaves to the coach
        buildUpField.text = t.buildUp > 0 ? week(t.buildUp - 1) : ""
        peakField.text = t.peak > 0 ? week(t.peak - 1) : ""
        dirty = true
    }

    function select(id) {
        mazId = id
        const m = id !== "" ? Plan.maz(id) : null
        nameField.text = m ? m.name : ""
        shortField.text = m ? m.shortName : ""
        men.checked = !m || m.sex === 0
        women.checked = m && m.sex === 1
        fromField.text = m ? m.from : ""
        toField.text = m ? m.to : ""
        buildUpField.text = m ? m.buildUp : ""
        peakField.text = m ? m.peakPhase : ""
        noteField.text = m ? m.note : ""
        template = null
        templateTexts = ["", "", ""]
        templateBox.currentIndex = 0
        error = ""
        errorField = ""
        dirty = false
        reloadAthletes()
    }

    function reloadAthletes() {
        athletes = mazId !== "" ? Plan.mazAthletes(mazId) : []
    }

    // The targets typed so far: a click on another MAZ or a button does not
    // take the focus, so the field in use has not saved its own yet.
    // False when they cannot be stored; they stay in the fields then.
    function saveTargets() {
        let ok = true
        for (let i = 0; i < athleteRows.count; ++i) {
            const row = athleteRows.itemAtIndex(i)
            if (row)
                ok = row.saveRow() && ok
        }
        if (!ok) {
            error = Store.saveError()
            errorField = ""
        }
        return ok
    }

    function save() {
        if (!saveTargets())
            return
        const r = Plan.saveMaz({
            id: mazId, name: nameField.text, shortName: shortField.text, sex: women.checked ? 1 : 0,
            from: fromField.text, to: toField.text, buildUp: buildUpField.text, peakPhase: peakField.text,
            note: noteField.text, template: pane.mazId === "" && pane.template ? pane.template.key : ""
        })
        error = r.error
        errorField = r.field || ""
        if (error === "")
            select(r.id)
    }

    // Before another MAZ or its Rahmenorientierung is shown: what was
    // edited is saved, as the session panel does. False when it cannot
    // be; the form then stays and says why.
    function leave() {
        if (dirty)
            save()
        return !dirty && saveTargets()
    }

    spacing: 8

    ListPanel {
        objectName: "mazList"
        Layout.preferredWidth: 300
        Layout.fillHeight: true
        model: Plan.mazList
        emptyText: "Noch kein MAZ."
        addText: "Neuer MAZ"
        onAddClicked: if (pane.leave()) pane.select("")
        delegate: ListRow {
            required property var modelData
            highlighted: modelData.id === pane.mazId
            deleteToolTip: "MAZ löschen"
            onClicked: if (pane.leave()) pane.select(modelData.id)
            onDeleteRequested: {
                deleteConfirm.mazId = modelData.id
                deleteConfirm.name = modelData.displayName
                deleteConfirm.open()
            }
            contentItem: ColumnLayout {
                spacing: 0
                Label { text: modelData.displayName; elide: Text.ElideRight; Layout.fillWidth: true }
                Label {
                    text: modelData.from + " – " + modelData.to + "  ·  " + (modelData.sex === 0 ? "Männer" : "Frauen")
                    font.pixelSize: 11
                    color: Styles.TokenInterface.semantics.text_muted
                }
            }
        }
    }

    Panel {
        Layout.fillWidth: true
        Layout.fillHeight: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 8

            GridLayout {
                columns: 4
                columnSpacing: 12
                rowSpacing: 8

                Label {
                    Layout.columnSpan: 4
                    text: pane.mazId === "" ? "Neuer Makrozyklus" : "Makrozyklus bearbeiten"
                    font.bold: true
                    font.pixelSize: 16
                }
                Label { text: "Bezeichnung*:" }
                TextField {
                    id: nameField
                    objectName: "mazName"
                    Layout.preferredWidth: 260
                    error: pane.errorField === "name"
                    onTextEdited: pane.edited("name")
                }
                Label { text: "Kurzbezeichnung:" }
                TextField { id: shortField; objectName: "mazShort"; Layout.preferredWidth: 100; onTextEdited: pane.dirty = true }
                // What is missing or wrong, under the row of its field
                Item { visible: pane.errorField === "name"; implicitWidth: 1 }
                Label {
                    objectName: "nameError"
                    visible: pane.errorField === "name"
                    Layout.columnSpan: 3
                    text: pane.error
                    color: Styles.TokenInterface.semantics.danger_default
                    font.pixelSize: 12
                }
                Label { text: "Für:" }
                RowLayout {
                    spacing: 8
                    RadioButton { id: men; text: "Männer"; onToggled: pane.dirty = true }
                    RadioButton { id: women; text: "Frauen"; onToggled: pane.dirty = true }
                }
                // Only for a new MAZ; kept in the grid, so the rows stay
                Label { text: "Vorlage:"; opacity: templateBox.enabled ? 1 : 0 }
                ComboBox {
                    id: templateBox
                    objectName: "templateBox"
                    enabled: pane.mazId === ""
                    opacity: enabled ? 1 : 0
                    Layout.preferredWidth: 220
                    model: [{ key: "", text: "keine" }].concat(Plan.rtkTemplates())
                    textRole: "text"
                    valueRole: "key"
                    onActivated: {
                        pane.template = currentIndex > 0 ? model[currentIndex] : null
                        pane.applyTemplate()
                    }
                }
                Label { text: "Woche von*:" }
                WeekField {
                    id: fromField
                    objectName: "mazFrom"
                    error: pane.errorField === "from"
                    onTextEdited: {
                        pane.edited("from")
                        if (pane.template && monday !== "")
                            pane.applyTemplate()
                    }
                }
                Label { text: "bis*:" }
                WeekField {
                    id: toField
                    objectName: "mazTo"
                    error: pane.errorField === "to"
                    onTextEdited: pane.edited("to")
                }
                RangeLink { from: fromField; to: toField; kind: "week" }
                Item { visible: pane.errorField === "from" || pane.errorField === "to"; implicitWidth: 1 }
                Label {
                    objectName: "weeksError"
                    visible: pane.errorField === "from" || pane.errorField === "to"
                    Layout.columnSpan: 3
                    text: pane.error
                    color: Styles.TokenInterface.semantics.danger_default
                    font.pixelSize: 12
                }
                Label { text: "Aufbauphase ab:" }
                WeekField {
                    id: buildUpField
                    objectName: "mazBuildUp"
                    error: pane.errorField === "buildUp"
                    onTextEdited: pane.edited("buildUp")
                }
                Label { text: "Leistungsausprägung ab:" }
                WeekField {
                    id: peakField
                    objectName: "mazPeak"
                    error: pane.errorField === "peak"
                    onTextEdited: pane.edited("peak")
                }
                Item { visible: pane.errorField === "buildUp" || pane.errorField === "peak"; implicitWidth: 1 }
                Label {
                    objectName: "phaseError"
                    visible: pane.errorField === "buildUp" || pane.errorField === "peak"
                    Layout.columnSpan: 3
                    text: pane.error
                    color: Styles.TokenInterface.semantics.danger_default
                    font.pixelSize: 12
                }
                Label { text: "Bemerkung:" }
                TextField { id: noteField; Layout.columnSpan: 3; Layout.fillWidth: true; onTextEdited: pane.dirty = true }
            }

            RowLayout {
                spacing: 8
                IconButton {
                    iconName: pane.mazId === "" ? "plus" : "save"
                    text: pane.mazId === "" ? "Hinzufügen" : "Speichern"
                    highlighted: true
                    enabled: pane.dirty || pane.mazId === ""
                    onClicked: pane.save()
                }
                IconButton {
                    iconName: "target"
                    text: "Rahmenorientierung"
                    enabled: pane.mazId !== ""
                    onClicked: if (pane.leave()) pane.openFramework(pane.mazId)
                }
                IconButton {
                    iconName: "file-down"
                    text: "Export"
                    enabled: pane.mazId !== ""
                    onClicked: {
                        exportDialog.selectedFile = Store.suggestedExportUrl().toString().replace(/\.bak$/, "_maz.bak")
                        exportDialog.open()
                    }
                }
                // Errors without a field (saving, the export)
                Label { text: pane.error; color: Styles.TokenInterface.semantics.danger_default; visible: pane.error !== "" && pane.errorField === "" }
                Item { Layout.fillWidth: true }
                Label {
                    objectName: "saveNote"
                    visible: pane.dirty
                    text: "Wird beim Wechsel gespeichert"
                    font.pixelSize: 11
                    color: Styles.TokenInterface.semantics.text_muted
                }
                Label { text: "* Pflichtfeld"; font.pixelSize: 11; color: Styles.TokenInterface.semantics.text_muted }
            }

            Rectangle { Layout.fillWidth: true; height: 1; color: Styles.TokenInterface.semantics.stroke_subtle }

            Label { text: "Sportler im MAZ"; font.bold: true; visible: pane.mazId !== "" }
            RowLayout {
                visible: pane.mazId !== ""
                spacing: 8
                Label { text: "Auswahl"; Layout.preferredWidth: 50; font.pixelSize: 11 }
                Label { text: "Sportler"; Layout.preferredWidth: 180; font.pixelSize: 11 }
                Label { text: "Gew.-Kl."; Layout.preferredWidth: 60; font.pixelSize: 11 }
                Label { text: "Ziel Reißen"; Layout.preferredWidth: 70; font.pixelSize: 11 }
                Label { text: "Ziel Stoßen"; Layout.preferredWidth: 70; font.pixelSize: 11 }
                Label { text: "WK Reißen"; Layout.preferredWidth: 70; font.pixelSize: 11 }
                Label { text: "WK Stoßen"; Layout.preferredWidth: 70; font.pixelSize: 11 }
            }
            ListView {
                id: athleteRows
                boundsBehavior: Flickable.StopAtBounds
                visible: pane.mazId !== ""
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                // The form spacing between the rows of fields
                spacing: 8
                model: pane.athletes
                // Every row stays: one scrolled away may hold a typed target
                cacheBuffer: 100000
                ScrollBar.vertical: AppScrollBar {}
                delegate: RowLayout {
                    id: athleteRow
                    required property var modelData
                    spacing: 8
                    // What was saved last: leaving a field saves only a change,
                    // as every save makes the plans reload
                    // (set once: as a binding it would follow every keystroke)
                    property string saved
                    Component.onCompleted: saved = JSON.stringify(values())
                    // The targets against the development curve, as typed
                    readonly property var check: (Store.dataVersion,
                                                  Plan.targetCheck(pane.mazId, modelData.athleteId,
                                                                   Store.kgValue(ts.text), Store.kgValue(tc.text)))
                    function values() {
                        return {
                            selected: selectedBox.checked,
                            weightClass: parseInt(wc.text) || 0,
                            targetSnatch: Store.kgValue(ts.text), targetCleanJerk: Store.kgValue(tc.text),
                            compSnatch: Store.kgValue(cs.text), compCleanJerk: Store.kgValue(cc.text)
                        }
                    }
                    function saveRow() {
                        const now = JSON.stringify(values())
                        if (now === saved)
                            return true
                        if (!Plan.saveMazAthlete(Object.assign({ mazId: pane.mazId, athleteId: modelData.athleteId,
                                                                 note: modelData.note }, values())))
                            return false
                        saved = now
                        return true
                    }
                    CheckBox {
                        id: selectedBox
                        objectName: "selected"
                        Layout.preferredWidth: 50
                        checked: modelData.selected
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: "In der Gruppenanalyse des MAZ"
                        onToggled: athleteRow.saveRow()
                    }
                    Label { text: modelData.displayName; Layout.preferredWidth: 180; elide: Text.ElideRight }
                    TextField {
                        id: wc
                        Layout.preferredWidth: 60
                        text: modelData.weightClass || ""
                        validator: IntValidator { bottom: 0; top: 300 }
                        onEditingFinished: athleteRow.saveRow()
                    }
                    TextField {
                        id: ts
                        objectName: "targetSnatch"
                        Layout.preferredWidth: 70
                        text: modelData.targetSnatch > 0 ? Store.kgText(modelData.targetSnatch) : ""
                        placeholderText: athleteRow.check.has ? String(athleteRow.check.proposedSnatch) : ""
                        validator: KgValidator {}
                        onEditingFinished: athleteRow.saveRow()
                    }
                    TextField {
                        id: tc
                        objectName: "targetCleanJerk"
                        Layout.preferredWidth: 70
                        text: modelData.targetCleanJerk > 0 ? Store.kgText(modelData.targetCleanJerk) : ""
                        placeholderText: athleteRow.check.has ? String(athleteRow.check.proposedCleanJerk) : ""
                        validator: KgValidator {}
                        onEditingFinished: athleteRow.saveRow()
                    }
                    TextField {
                        id: cs
                        Layout.preferredWidth: 70
                        text: modelData.compSnatch > 0 ? Store.kgText(modelData.compSnatch) : ""
                        validator: KgValidator {}
                        onEditingFinished: athleteRow.saveRow()
                    }
                    TextField {
                        id: cc
                        Layout.preferredWidth: 70
                        text: modelData.compCleanJerk > 0 ? Store.kgText(modelData.compCleanJerk) : ""
                        validator: KgValidator {}
                        onEditingFinished: athleteRow.saveRow()
                    }
                    IconToolButton {
                        iconName: "trash-2"
                        toolTip: "Aus dem MAZ entfernen"
                        onClicked: {
                            if (!pane.saveTargets())
                                return
                            Plan.removeMazAthlete(pane.mazId, modelData.athleteId)
                            pane.reloadAthletes()
                        }
                    }
                    // A hint, never a block: the targets against the curve
                    // of the athlete's yearly bests, and its proposal
                    IconToolButton {
                        objectName: "takeTarget"
                        visible: athleteRow.check.has === true
                        iconName: "target"
                        toolTip: athleteRow.check.has
                                 ? "Vorschlag der Entwicklungskurve übernehmen: " + athleteRow.check.proposedSnatch
                                   + " / " + athleteRow.check.proposedCleanJerk + " kg" : ""
                        onClicked: {
                            ts.text = athleteRow.check.proposedSnatch
                            tc.text = athleteRow.check.proposedCleanJerk
                            athleteRow.saveRow()
                        }
                    }
                    Label {
                        objectName: "targetHint"
                        visible: athleteRow.check.has === true
                        // Elided at the pane's edge
                        Layout.maximumWidth: Math.max(60, Math.min(380, athleteRow.ListView.view.width - x))
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        text: athleteRow.check.text || ""
                        color: athleteRow.check.verdict === "high" || athleteRow.check.verdict === "low"
                               ? Styles.TokenInterface.semantics.danger_default
                               : Styles.TokenInterface.semantics.text_muted
                        HoverHandler { id: hintHover }
                        ToolTip.visible: hintHover.hovered && truncated
                        ToolTip.text: text
                    }
                }
            }
            RowLayout {
                spacing: 8
                visible: pane.mazId !== ""
                ComboBox {
                    id: addAthlete
                    implicitWidth: 220
                    model: Store.selectableAthletes.filter(a => !pane.athletes.some(x => x.athleteId === a.id))
                    textRole: "displayName"
                    valueRole: "id"
                }
                IconButton {
                    iconName: "user-plus"
                    text: "Sportler hinzufügen"
                    enabled: addAthlete.currentIndex >= 0
                    onClicked: {
                        if (!pane.saveTargets())
                            return
                        Plan.saveMazAthlete({ mazId: pane.mazId, athleteId: addAthlete.currentValue })
                        pane.reloadAthletes()
                    }
                }
            }
            Item { Layout.fillHeight: true; visible: pane.mazId === "" }
        }
    }

    AppDialog {
        id: deleteConfirm
        property string mazId
        property string name
        title: "MAZ löschen?"
        standardButtons: Dialog.Yes | Dialog.No
        Label { text: deleteConfirm.name + " wird mit seiner Rahmenorientierung gelöscht.\nDie ITP der Sportler bleiben erhalten." }
        onAccepted: {
            const wasSelected = deleteConfirm.mazId === pane.mazId
            Plan.removeMaz(deleteConfirm.mazId)
            if (wasSelected)
                pane.select("")
        }
    }

    FileDialog {
        id: exportDialog
        title: "MAZ exportieren"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "bak"
        nameFilters: ["Datensicherung (*.bak)"]
        onAccepted: pane.error = Plan.exportMaz(selectedFile, pane.mazId).split("\n")[0]
    }

    // Another project or an import: what is stored there now, so the old
    // MAZ is not saved into it
    Connections {
        target: Store
        function onDataReplaced() {
            const list = Plan.mazList
            pane.select(list.some(m => m.id === pane.mazId) ? pane.mazId : list.length > 0 ? list[0].id : "")
        }
    }

    Component.onCompleted: select(Plan.mazList.length > 0 ? Plan.mazList[0].id : "")
}

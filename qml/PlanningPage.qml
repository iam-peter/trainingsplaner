import QtQuick
import TrainingsplanerStyle as Styles
import QtQuick.Controls
import QtQuick.Layouts
import Trainingsplaner

// Long-term planning: macrocycles (MAZ), the framework plan of a MAZ (RO)
// and the individual training plan of an athlete (ITP).
Page {
    id: page

    readonly property alias mazPane: mazPane

    // The framework plan (Rahmenorientierung) of a MAZ is shown, opened
    // from the MAZ as in WinWoTA; otherwise the tabs are the athlete's
    property bool roMode: false
    property string athleteId
    property string mazId          // "" = own range
    property string ownFrom: Store.mondayOf(Store.today())
    property int ownWeeks: 12
    property int setIndex: 0

    // Plan.mazList (notified on every change of the plans) makes the MAZ
    // and the athlete's list follow changes too; a call alone is read once.
    // It is part of the condition: where QML is compiled to C++, a value
    // read only before a comma is left out, and the binding never updates
    readonly property var maz: mazId !== "" && Plan.mazList.length > 0 ? Plan.maz(mazId) : null
    readonly property string owner: roMode ? (mazId !== "" ? Plan.roOwner(mazId) : "") : athleteId
    readonly property string fromMonday: maz ? maz.fromMonday : ownFrom
    readonly property int weeks: maz ? maz.weeks : ownWeeks
    readonly property var exercises: Plan.exerciseSets[setIndex].exercises
    readonly property var mazChoices: roMode ? Plan.mazList
                                             : (athleteId !== "" ? (Plan.mazList, Plan.mazForAthlete(athleteId)) : [])

    // An ITP, a RO or Laststufen are shown, not the MAZ
    readonly property bool planShown: roMode || tabs.currentIndex > 0
    readonly property string undoLabel: Plan.undoRevision >= 0 ? Plan.undoLabel(owner) : ""
    readonly property string redoLabel: Plan.undoRevision >= 0 ? Plan.redoLabel(owner) : ""

    // Takes back the last change to the plan shown; the view then shows
    // what changed (Werte or Laststufen, with its exercise)
    function undo() { itpGrid.keepingCell(() => showChange(Plan.undo(owner))) }
    function redo() { itpGrid.keepingCell(() => showChange(Plan.redo(owner))) }
    function showChange(place) {
        if (place.monday === undefined)
            return
        const bar = roMode ? roTabs : tabs
        if (place.steps)
            stepsExercise.text = place.exercise
        bar.currentIndex = (place.steps ? 1 : 0) + (roMode ? 0 : 1)
        reloadSteps()
    }

    // For start options: "maz", "itp", "ro", "laststufen"
    function showTab(name) {
        if (name === "ro") {
            openFramework(roMazId)
            return
        }
        roMode = false
        tabs.currentIndex = name === "itp" ? 1 : name === "laststufen" ? 2 : 0
    }

    // The framework plan of a MAZ ("" = the one chosen last), in its own
    // view with a way back to the MAZ
    function openFramework(id) {
        roMode = true
        roTabs.currentIndex = 0
        if (id !== "")
            chooseMaz(id)
    }

    // Saves what is still being typed in the grid and the Laststufen, and
    // the MAZ form's edits; false when something cannot be saved, and its
    // tab is shown with the reason
    function leave() {
        itpGrid.endEditing()
        for (let i = 0; i < stepModel.count; ++i) {
            const row = stepsList.itemAtIndex(i)
            if (row)
                row.commit()
            else if (stepModel.get(i).draft !== "")
                retrySteps(i)
        }
        const unread = firstDraft()
        if (unread >= 0) {
            (roMode ? roTabs : tabs).currentIndex = roMode ? 1 : 2
            stepsList.positionViewAtIndex(unread, ListView.Contain)
            return false
        }
        if (mazPane.leave())
            return true
        roMode = false
        tabs.currentIndex = 0
        return false
    }

    function closeFramework() {
        roMode = false
        tabs.currentIndex = 0
    }

    // The period chosen for ITP and for RO, kept apart, so switching
    // between them comes back to what was chosen: for ITP a MAZ of the
    // athlete or "" (own range), for RO a MAZ
    property string itpMazId: ""
    property bool itpMazChosen: false
    property string roMazId: ""

    function chooseMaz(id) {
        mazId = id
        if (roMode) {
            roMazId = id
        } else {
            itpMazId = id
            itpMazChosen = true
        }
    }

    // Picks the first athlete while none is chosen; off in the window,
    // which chooses for all pages
    property bool choosesAthlete: true

    function selectDefaults() {
        if (choosesAthlete && athleteId === "" && Store.selectableAthletes.length > 0)
            athleteId = Store.selectableAthletes[0].id
        // The mode's own choice; a MAZ no longer there (or not the
        // athlete's) gives way to the first one, an own range chosen for
        // ITP stays
        let id = roMode ? roMazId : itpMazId
        const ownRange = !roMode && itpMazChosen && id === ""
        if (id !== "" && !mazChoices.some(m => m.id === id))
            id = ""
        if (id === "" && !ownRange && mazChoices.length > 0)
            id = mazChoices[0].id
        mazId = id
    }

    onRoModeChanged: selectDefaults()
    onMazChoicesChanged: selectDefaults()
    onAthleteIdChanged: selectDefaults()
    Component.onCompleted: selectDefaults()
    // The grid reloads only while it shows: reloading updates every cell,
    // half a second for a year's plan, and a hidden one would make each
    // save elsewhere (a target in the MAZ) wait for it. Hidden, it only
    // notes the change and reloads when it shows again.
    property bool itpStale: false
    Connections {
        target: Plan
        function onChanged() {
            page.reloadSteps()
            if (itpGrid.visible)
                itpGrid.model.reload()
            else
                page.itpStale = true
        }
    }
    Connections {
        target: itpGrid
        function onVisibleChanged() {
            if (itpGrid.visible && page.itpStale) {
                page.itpStale = false
                itpGrid.model.reload()
            }
        }
    }

    header: AppToolBar {
        RowLayout {
            spacing: 8
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            AppTabBar {
                id: tabs
                objectName: "planningTabs"
                visible: !page.roMode
                Layout.preferredWidth: 420
                AppTabButton { text: "MAZ" }
                AppTabButton { text: "ITP" }
                AppTabButton { text: "Laststufen" }
            }
            // The framework plan, opened from a MAZ: back to it, and its
            // two views
            IconButton {
                objectName: "backToMaz"
                visible: page.roMode
                iconName: "chevron-left"
                text: "MAZ"
                toolTip: "Zurück zum MAZ"
                onClicked: page.closeFramework()
            }
            Label {
                visible: page.roMode
                text: "Rahmenorientierung"
                font.bold: true
                Layout.leftMargin: 4
                Layout.rightMargin: 8
            }
            AppTabBar {
                id: roTabs
                objectName: "roTabs"
                visible: page.roMode
                Layout.preferredWidth: 280
                AppTabButton { text: "Werte" }
                AppTabButton { text: "Laststufen" }
            }
            Item { Layout.fillWidth: true }
            RowLayout {
                visible: page.planShown
                spacing: -Styles.Primitives.stroke.thin
                IconButton {
                    objectName: "planUndo"
                    iconName: "undo-2"
                    groupPosition: Styles.GroupStyle.Position.First
                    enabled: page.undoLabel !== ""
                    toolTip: "Rückgängig: " + page.undoLabel + " (Strg+Z)"
                    onClicked: page.undo()
                }
                IconButton {
                    objectName: "planRedo"
                    iconName: "redo-2"
                    groupPosition: Styles.GroupStyle.Position.Last
                    enabled: page.redoLabel !== ""
                    toolTip: "Wiederholen: " + page.redoLabel + " (Strg+Y)"
                    onClicked: page.redo()
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        // Lined up with the toolbar above (8 px from the window edge)
        anchors.margins: 8
        spacing: 8

        // Whose plan: the athlete and one of their MAZ (ITP), or a MAZ (RO)
        RowLayout {
            visible: page.roMode || tabs.currentIndex > 0
            spacing: 8
            ValueComboBox {
                visible: !page.roMode
                implicitWidth: 200
                model: Store.selectableAthletes
                value: page.athleteId
                onChosen: (v) => page.athleteId = v
            }
            ValueComboBox {
                id: mazBox
                objectName: "mazBox"
                implicitWidth: 260
                model: (page.roMode ? [] : [{ id: "", displayName: "eigener Zeitraum" }]).concat(page.mazChoices)
                value: page.mazId
                displayText: currentIndex < 0 ? "MAZ wählen" : currentText
                onChosen: (v) => page.chooseMaz(v)
            }
            Label { visible: page.maz === null && !page.roMode; text: "ab" }
            WeekField {
                visible: page.maz === null && !page.roMode
                text: Plan.weekLabel(page.ownFrom)
                onEditingFinished: if (monday !== "") page.ownFrom = monday
                onWeekPicked: (m) => page.ownFrom = m
            }
            SpinBox {
                visible: page.maz === null && !page.roMode
                from: 1; to: 104; editable: true
                value: page.ownWeeks
                onValueModified: page.ownWeeks = value
            }
            Label { visible: page.maz === null && !page.roMode; text: "Wochen" }
            Label {
                visible: page.maz !== null
                text: page.maz ? page.maz.from + " – " + page.maz.to + " (" + page.maz.weeks + " Wochen)" : ""
                color: Styles.TokenInterface.semantics.text_muted
            }
            Item { Layout.fillWidth: true }
        }

        StackLayout {
            currentIndex: page.roMode ? roTabs.currentIndex + 1 : tabs.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true

            MazPane {
                id: mazPane
                objectName: "mazPane"
                onOpenFramework: (id) => page.openFramework(id)
            }

            // Week targets
            ColumnLayout {
                spacing: 8
                RowLayout {
                    spacing: 8
                    ComboBox {
                        // Gives way to the buttons in a small window
                        Layout.fillWidth: true
                        Layout.minimumWidth: 160
                        Layout.maximumWidth: 340
                        implicitWidth: 340
                        model: Plan.exerciseSets.map(s => s.name)
                        currentIndex: page.setIndex
                        onActivated: page.setIndex = currentIndex
                    }
                    CheckBox { id: averageAll; text: "Durchschnitt über alle Wochen" }
                    Item { Layout.fillWidth: true }
                    Label {
                        visible: page.roMode
                        text: "MHG und BW in % der Zielleistung"
                        color: Styles.TokenInterface.semantics.text_muted
                    }
                    IconButton {
                        iconName: "copy"
                        text: "Vorlage"
                        enabled: page.owner !== "" && page.weeks > 0
                        onClicked: templateDialog.open()
                    }
                    IconButton {
                        objectName: "scaleButton"
                        iconName: "percent"
                        text: "Skalieren"
                        toolTip: "Gewählte Wochen und Werte um einen Faktor ändern, z. B. 90 % nach einer Krankheit"
                        enabled: page.owner !== "" && page.weeks > 0
                        onClicked: scaleDialog.open()
                    }
                    IconButton {
                        objectName: "planViewButton"
                        iconName: "printer"
                        text: "Ansicht"
                        toolTip: "Den Plan als Tabelle ansehen, drucken oder als PDF speichern (Strg+P)"
                        enabled: page.owner !== "" && page.weeks > 0
                        onClicked: planView.show()
                    }
                    IconButton {
                        visible: !page.roMode
                        iconName: "chart-line"
                        text: "Grafik"
                        enabled: page.athleteId !== "" && page.weeks > 0
                        onClicked: loadChart.show(page.athleteId, page.fromMonday, page.mazId,
                                                  page.exercises.find(e => e > 0) || 1)
                    }
                }
                ItpGrid {
                    id: itpGrid
                    objectName: "itpGrid"
                    onUndoPressed: page.undo()
                    onRedoPressed: page.redo()
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    owner: page.owner
                    fromMonday: page.fromMonday
                    weeks: page.owner !== "" ? page.weeks : 0
                    exercises: page.exercises
                    mazId: page.mazId
                    averageAllWeeks: averageAll.checked
                }
            }

            // Planned weight steps of one exercise
            ColumnLayout {
                spacing: 8
                RowLayout {
                    spacing: 8
                    Label { text: "Übung:" }
                    TextField {
                        id: stepsExercise
                        implicitWidth: 50
                        text: "1"
                        horizontalAlignment: TextInput.AlignHCenter
                        validator: IntValidator { bottom: 1; top: 45 }
                        onEditingFinished: page.reloadSteps()
                    }
                    IconButton {
                        iconName: "layout-grid"
                        toolTip: "Übung auswählen"
                        onClicked: stepsPicker.open()
                        ExercisePicker {
                            id: stepsPicker
                            y: parent.height + 2
                            current: parseInt(stepsExercise.text) || 0
                            onPicked: (id) => { stepsExercise.text = id; page.reloadSteps() }
                        }
                    }
                    Label { text: Store.exerciseName(parseInt(stepsExercise.text) || 0); font.bold: true }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: page.roMode ? "Gewicht in % der Zielleistung, z.B. 70/3/2 75/3/2"
                                          : "Laststufen als kg/Wdh/Sätze, z.B. 80/3/2 85/3/2"
                        color: Styles.TokenInterface.semantics.text_muted
                    }
                }
                Label { id: stepsError; objectName: "stepsError"; color: Styles.TokenInterface.semantics.danger_default; visible: text !== "" }
                ListView {
                    boundsBehavior: Flickable.StopAtBounds
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    // The form spacing between the rows of fields
                    spacing: 8
                    id: stepsList
                    objectName: "stepsList"
                    model: stepModel
                    ScrollBar.vertical: AppScrollBar {}
                    delegate: RowLayout {
                        id: stepRow
                        required property int index
                        required property string label
                        required property string monday
                        required property string stored
                        required property string figures
                        required property string draft
                        function commit() { return stepsField.commit() }
                        width: ListView.view.width - (ListView.view.ScrollBar.vertical?.room ?? 0)
                        spacing: 8
                        Label { text: stepRow.label; Layout.preferredWidth: 80 }
                        TextField {
                            id: stepsField
                            objectName: "steps" + stepRow.index
                            Layout.fillWidth: true
                            text: stepRow.draft !== "" ? stepRow.draft : stepRow.stored
                            error: stepRow.draft !== ""
                            font.family: "JetBrains Mono"
                            // While something is typed, Ctrl+Z is the field's own
                            Keys.onPressed: (event) => {
                                if (text !== stepRow.stored)
                                    return
                                if (event.matches(StandardKey.Undo)) {
                                    event.accepted = true
                                    page.undo()
                                } else if (event.matches(StandardKey.Redo)
                                           || (event.key === Qt.Key_Y && event.modifiers === Qt.ControlModifier)) {
                                    event.accepted = true
                                    page.redo()
                                }
                            }
                            onEditingFinished: commit()
                            // False when the text could not be stored; the
                            // model keeps it then, also scrolled out of view
                            function commit() {
                                if (text === stepRow.stored && stepRow.draft === "")
                                    return true
                                const typed = text
                                const problem = typed === stepRow.stored ? ""
                                                : Plan.setPlannedSteps(page.owner, page.stepsOf, stepRow.monday, typed)
                                stepModel.setProperty(stepRow.index, "draft", problem !== "" ? typed : "")
                                stepModel.setProperty(stepRow.index, "refused", problem.startsWith("Speichern fehlgeschlagen"))
                                if (problem === "")
                                    text = Qt.binding(() => stepRow.draft !== "" ? stepRow.draft : stepRow.stored)
                                stepsError.text = problem !== "" ? stepRow.label + ": " + problem
                                                  : page.firstDraft() >= 0 ? stepsError.text : ""
                                return problem === ""
                            }
                        }
                        Label {
                            Layout.preferredWidth: 220
                            text: stepRow.figures
                            color: Styles.TokenInterface.semantics.text_muted
                        }
                    }
                }
            }
        }
    }

    // The weeks' steps. Other weeks, another plan or exercise make new rows;
    // a change of the same ones is written into them, so the field in use
    // keeps the focus and one that cannot be read keeps its text (draft)
    ListModel { id: stepModel }
    property string stepsShown
    property int stepsOf: 0 // the rows' exercise
    property bool stepsChanging: false
    function reloadSteps() {
        const exercise = parseInt(stepsExercise.text) || 0
        const rows = owner !== "" && weeks > 0 ? Plan.plannedSteps(owner, exercise, fromMonday, weeks) : []
        const shown = [owner, exercise, fromMonday, weeks].join("|")
        if (shown !== stepsShown) {
            const lost = firstDraft()
            const row = lost >= 0 ? stepModel.get(lost) : null
            // Another MAZ or athlete gets here several times at once (its
            // plan, first week and number of weeks): the first time finds
            // the text, the others must not take the message back
            if (row)
                stepsError.text = "Nicht übernommen (Übung " + stepsOf + ", " + row.label + "): " + row.draft
            else if (!stepsChanging)
                stepsError.text = ""
            stepsChanging = true
            Qt.callLater(() => { stepsChanging = false })
            stepModel.clear()
            stepsShown = shown
            stepsOf = exercise
        }
        rows.forEach((r, i) => {
            const row = { label: r.label, monday: r.monday, stored: r.text,
                          figures: r.wh > 0 ? "WH " + r.wh + "   MHG " + r.mhg + "   BW " + r.bwText : "" }
            if (i < stepModel.count)
                stepModel.set(i, row)
            else
                stepModel.append(Object.assign({ draft: "", refused: false }, row))
        })
    }
    // A row scrolled out of view has no field to commit: its text is tried
    // again from the model, as it may well go in by now
    function retrySteps(i) {
        const row = stepModel.get(i)
        const typed = row.draft
        const problem = Plan.setPlannedSteps(owner, stepsOf, row.monday, typed)
        stepModel.setProperty(i, "draft", problem !== "" ? typed : "")
        stepModel.setProperty(i, "refused", problem.startsWith("Speichern fehlgeschlagen"))
        if (problem !== "")
            stepsError.text = row.label + ": " + problem
        else if (firstDraft() < 0)
            stepsError.text = ""
    }
    // The first row whose text could not be stored, -1 without one
    function firstDraft() {
        for (let i = 0; i < stepModel.count; ++i)
            if (stepModel.get(i).draft !== "")
                return i
        return -1
    }
    // Something could not be stored, for a reason outside of the fields
    function saveFailed() {
        for (let i = 0; i < stepModel.count; ++i)
            if (stepModel.get(i).refused)
                return true
        return mazPane.error.startsWith("Speichern fehlgeschlagen")
    }
    onOwnerChanged: reloadSteps()
    onFromMondayChanged: reloadSteps()
    onWeeksChanged: reloadSteps()

    // Why a template could not be taken over
    AppDialog {
        id: templateError
        objectName: "templateError"
        property alias text: templateErrorLabel.text
        title: "Vorlage nicht übernommen"
        standardButtons: Dialog.Ok
        Label {
            id: templateErrorLabel
            width: 460
            wrapMode: Text.Wrap
        }
    }
    // Template: RO of the MAZ, or another athlete's / MAZ's plan
    AppDialog {
        id: templateDialog
        objectName: "templateDialog"
        title: "Vorlage übernehmen"
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAboutToShow: fromRo.checked = !page.roMode && page.maz !== null
        ColumnLayout {
            spacing: 8
            RadioButton {
                id: fromRo
                visible: !page.roMode
                enabled: page.maz !== null
                checked: !(page.roMode || page.maz === null)
                text: "Rahmenorientierung des MAZ (Prozente mit den Zielleistungen umgerechnet)"
            }
            RadioButton {
                id: fromOther
                checked: page.roMode || page.maz === null
                text: page.roMode ? "Rahmenorientierung eines anderen MAZ" : "ITP eines anderen Sportlers"
            }
            RowLayout {
                spacing: 8
                enabled: fromOther.checked
                Layout.leftMargin: 24
                ComboBox {
                    id: otherAthlete
                    objectName: "templateAthlete"
                    visible: !page.roMode
                    implicitWidth: 200
                    model: Store.selectableAthletes.filter(a => a.id !== page.athleteId)
                    textRole: "displayName"
                    valueRole: "id"
                }
                ComboBox {
                    id: otherMaz
                    implicitWidth: 260
                    model: page.roMode ? Plan.mazList.filter(m => m.id !== page.mazId)
                                       : [{ id: "", displayName: "gleicher Zeitraum", fromMonday: page.fromMonday, weeks: page.weeks }]
                                         .concat(otherAthlete.currentIndex >= 0 ? (Plan.mazList, Plan.mazForAthlete(otherAthlete.currentValue)) : [])
                    textRole: "displayName"
                    valueRole: "id"
                }
            }
            Label {
                text: "Die vorhandenen Werte im Zeitraum werden überschrieben."
                color: Styles.TokenInterface.semantics.danger_default
            }
        }
        onAccepted: {
            if (fromRo.checked && page.maz) {
                const problem = Plan.itpFromRoProblem(page.mazId, page.athleteId)
                if (problem !== "" || !Plan.itpFromRo(page.mazId, page.athleteId)) {
                    templateError.text = problem || Store.saveError()
                    templateError.open()
                }
                return
            }
            const src = otherMaz.model[otherMaz.currentIndex]
            if (!src)
                return
            const fromOwner = page.roMode ? Plan.roOwner(src.id) : otherAthlete.currentValue
            if (!Plan.copyPlan(fromOwner, src.fromMonday, page.owner, page.fromMonday, Math.min(src.weeks, page.weeks))) {
                templateError.text = Store.saveError()
                templateError.open()
            }
        }
    }

    ScaleDialog {
        id: scaleDialog
        owner: page.owner
        fromMonday: page.fromMonday
        weeks: page.weeks
        exercises: page.exercises
        setName: Plan.exerciseSets[page.setIndex].name
        percent: page.roMode
    }

    // The plan shown as a table to print
    PlanViewDialog {
        id: planView
        objectName: "planViewDialog"
        owner: page.owner
        mazId: page.mazId
        fromMonday: page.fromMonday
        weeks: page.weeks
        exercises: page.exercises
    }
    Shortcut {
        sequences: [StandardKey.Print]
        enabled: page.visible && page.planShown && DialogStack.open === 0 && page.owner !== "" && page.weeks > 0
        onActivated: planView.show()
    }

    // The ITP against the weeks done: the load chart
    LoadChartDialog {
        id: loadChart
        objectName: "loadChartDialog"
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Trainingsplaner
import TrainingsplanerStyle as Styles

// Weight steps of one exercise: kg on top, reps per set (SG) and sets (ANZ)
// below, failed attempts (UG) in actual weeks. There is always one empty
// step at the end; typing into it adds the next.
RowLayout {
    id: root

    property var initialSteps: []   // read once
    property bool actual: false
    property var steps: []
    property var stats: ({})
    // What the athlete usually adds from one step to the next (Store.usualJump)
    property real jump: 5
    // Steps whose kg were proposed, not typed: they follow the step before
    property var proposed: []
    // The athlete's earlier steps of this exercise (Store.recentSteps),
    // offered under the first weight while the line has no reps yet
    property var suggestions: []
    readonly property bool fresh: (stats, !steps.some(s => s && s.reps > 0))

    // An earlier line taken whole; the focus goes to the empty step after it
    function takeSuggestion(list) {
        setSteps(list)
        const last = stepRepeater.itemAt(stepRepeater.count - 1)
        if (last)
            last.focusKg()
    }

    // Where the weights begin, past the "KG:" labels, for what lines up
    // under them
    readonly property real stepsX: stepsFlow.x

    signal changed()

    // The whole line typed as notation, "70/3/2 80/2/2" (kg/SG/ANZ, in
    // the Ist /UG as fourth), as the Laststufen tab reads it: "/" typed in
    // a weight, or a paste there, opens one field for the line in place
    // of the steps; Enter or Tab takes it, Esc goes back unchanged
    property bool notationMode: false
    readonly property bool notationValid: parseNotation(notationField.text) !== null

    // Before saving: a line still being typed is taken. False when it
    // cannot be read; it stays shown then.
    function finish() {
        return !notationMode || applyNotation()
    }
    readonly property string typedNotation: notationMode ? notationField.text.trim() : ""

    // The steps as notation, without proposed weights
    function notation() {
        return value().map(s => Store.kgText(s.kg) + "/" + Math.max(1, s.reps) + "/" + Math.max(1, s.sets)
                           + (actual && s.failed > 0 ? "/" + s.failed : "")).join(" ")
    }

    // [{kg, reps, sets, failed}], or null when a part is no step. An
    // empty text is no step at all.
    function parseNotation(text) {
        // A comma between the steps separates them; one in a weight
        // ("62,5/3/2") is its decimal comma. As Planning::parseStepsText.
        // "62,50/3/2" can be either, and is refused
        if (/(^|[\s;,])\d+,\d{2,}(?=\/)/.test(text))
            return null
        const parts = text.replace(/(^|[\s;,])(\d+),(\d)(?=$|[\s;,\/])/g, "$1$2.$3").split(/[\s;,]+/).filter(x => x !== "")
        const list = []
        for (const part of parts) {
            // A step still being typed ("74/1/") is not wrong yet
            const n = part.replace(/\/+$/, "").split("/")
            if (n.length > (actual ? 4 : 3) || !/^\d+(\.\d?)?$/.test(n[0])
                || n.slice(1).some(x => !/^\d+$/.test(x)))
                return null
            const step = { kg: Store.kgValue(n[0]), reps: n.length > 1 ? parseInt(n[1]) : 1,
                           sets: n.length > 2 ? parseInt(n[2]) : 1, failed: n.length > 3 ? parseInt(n[3]) : 0 }
            if (step.kg <= 0 || step.kg > 999 || step.reps <= 0 || step.reps > 99
                || step.sets <= 0 || step.sets > 99 || step.failed > 9)
                return null
            list.push(step)
        }
        return list
    }

    // From the weight of a step: the line so far, with what that field
    // holds as the start of the step being typed
    function startNotation(index, kgText, typedText) {
        const isStep = (s, i) => s && s.kg > 0 && proposed.indexOf(i) < 0
        const before = steps.filter((s, i) => i < index && isStep(s, i))
        let text = before.map(s => Store.kgText(s.kg) + "/" + Math.max(1, s.reps) + "/" + Math.max(1, s.sets)
                                   + (actual && s.failed > 0 ? "/" + s.failed : "")).join(" ")
        // In the middle, or in a step that has its reps: the whole line
        if (steps.some((s, i) => isStep(s, i) && (i > index || (i === index && (s.reps > 0 || s.sets > 0)))))
            text = notation()
        else if (kgText !== "")
            text += (text !== "" ? " " : "") + kgText + typedText
        notationField.text = text
        notationMode = true
        notationField.forceActiveFocus()
        notationField.cursorPosition = text.length
    }

    // True when the line was taken (or there was nothing to take)
    function applyNotation() {
        const list = parseNotation(notationField.text)
        if (list === null)
            return false
        notationMode = false
        takeSuggestion(list)
        return true
    }

    function cancelNotation() {
        notationMode = false
        focusFirst()
    }

    // A weight typed into a step proposes the next one, weight + jump, as
    // long as that one was not typed itself; clearing it takes it back
    function propose(index) {
        const next = index + 1
        const isProposed = proposed.indexOf(next) >= 0
        // A weight typed there stays; a step with reps waits for its own
        if (steps[next] && ((steps[next].kg > 0 && !isProposed) || steps[next].reps > 0 || steps[next].sets > 0))
            return
        const kg = steps[index] && steps[index].kg > 0 ? Store.proposedWeight(steps[index].kg, jump) : 0
        // Nothing to propose, and nothing proposed to take back
        if (kg === 0 && !isProposed)
            return
        proposed = kg > 0 ? proposed.filter(i => i !== next).concat([next]) : proposed.filter(i => i !== next)
        setStep(next, "kg", kg)
        const item = stepRepeater.itemAt(next)
        if (item)
            item.showKg()
    }

    // ↑ / ↓ in reps, sets or UG: one more or less, between empty and max
    function bump(field, index, key, delta, max) {
        const v = Math.max(0, Math.min(max, (parseInt(field.text) || 0) + delta))
        field.text = v > 0 ? String(v) : ""
        // A count for a proposed weight takes it; none leaves it proposed
        if (v > 0)
            typed(index)
        setStep(index, key, v)
    }

    // The step's kg typed by hand: no longer a proposal
    function typed(index) {
        if (proposed.indexOf(index) >= 0)
            proposed = proposed.filter(i => i !== index)
    }

    // What a step still lacks, "" when none does: it could not be stored
    function problem() {
        for (const s of value()) {
            if (!(s.kg > 0))
                return "Bei einer Laststufe fehlt das Gewicht."
            if (!(s.reps > 0))
                return "Bei " + Store.kgText(s.kg) + " kg fehlen die Wiederholungen (SG)."
        }
        return ""
    }

    function value() {
        // A proposed weight nobody took up is no step
        return steps.filter((s, i) => s && (s.kg > 0 || s.reps > 0 || s.sets > 0) && proposed.indexOf(i) < 0)
    }

    // Replaces all steps (pasting copied steps)
    function setSteps(list) {
        steps = (list || []).map(s => ({ kg: s.kg, reps: s.reps, sets: s.sets, failed: s.failed || 0 }))
        proposed = []
        stepModel.clear()
        for (let i = 0; i <= steps.length; ++i)
            stepModel.append({})
        updateStats()
        changed()
    }

    function focusFirst() {
        if (stepRepeater.count > 0)
            stepRepeater.itemAt(0).focusKg()
    }

    // Without the proposed weights, which are no steps until taken
    function updateStats() {
        stats = Store.stats(steps.filter((s, i) => proposed.indexOf(i) < 0))
    }

    function setStep(index, key, val) {
        while (steps.length <= index)
            steps.push({ kg: 0, reps: 0, sets: 0, failed: 0 })
        steps[index][key] = val
        if (index === stepModel.count - 1 && val > 0)
            stepModel.append({})
        updateStats()
        changed()
    }

    function stepValue(index, key) {
        const s = steps[index]
        return s && s[key] > 0 ? (key === "kg" ? Store.kgText(s.kg) : String(s[key])) : ""
    }

    ListModel { id: stepModel }

    Component.onCompleted: {
        steps = (initialSteps || []).map(s => ({ kg: s.kg, reps: s.reps, sets: s.sets, failed: s.failed }))
        for (let i = 0; i <= steps.length; ++i)
            stepModel.append({})
        updateStats()
    }

    spacing: 8

    ColumnLayout {
        spacing: 2
        Layout.alignment: Qt.AlignTop
        Label { text: "KG:"; font.pixelSize: 11; Layout.preferredHeight: 30; verticalAlignment: Text.AlignVCenter }
        Label { text: root.actual ? "SG/ANZ/UG:" : "SG/ANZ:"; font.pixelSize: 11; Layout.preferredHeight: 26; verticalAlignment: Text.AlignVCenter }
    }

    TextField {
        id: notationField
        objectName: "notationField"
        visible: root.notationMode
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        implicitHeight: 30
        font.pixelSize: 15
        font.bold: true
        placeholderText: root.actual ? "z. B. 70/3/2 80/2/2/1 (kg/SG/ANZ/UG)" : "z. B. 70/3/2 80/2/2 (kg/SG/ANZ)"
        // What cannot be read is framed red and not taken
        error: !root.notationValid
        // Typed, so the panel holds a change: without knowing, it would show
        // another session and drop a line that cannot be read
        onTextChanged: if (root.notationMode) root.changed()
        ToolTip.visible: activeFocus
        ToolTip.text: root.notationValid ? "Enter oder Tab übernimmt die Zeile, Esc bricht ab"
                                         : "Je Laststufe kg/SG/ANZ" + (root.actual ? "/UG" : "") + ", durch Leerzeichen getrennt"
        Keys.onReturnPressed: root.applyNotation()
        Keys.onEnterPressed: root.applyNotation()
        Keys.onEscapePressed: root.cancelNotation()
        Keys.onTabPressed: (event) => { event.accepted = !root.applyNotation() }
        // Leaving it takes a line that can be read; one that cannot
        // stays shown until it is put right or Esc
        onActiveFocusChanged: if (!activeFocus && root.notationMode && root.notationValid) root.applyNotation()
    }

    Flow {
        id: stepsFlow
        visible: !root.notationMode
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            id: stepRepeater
            model: stepModel
            ColumnLayout {
                id: stepItem
                required property int index
                spacing: 2
                function focusKg() { kgField.forceActiveFocus() }
                function showKg() { kgField.text = root.stepValue(stepItem.index, "kg") }

                TextField {
                    id: kgField
                    objectName: "kg" + stepItem.index
                    Layout.preferredWidth: root.actual ? 82 : 57
                    implicitHeight: 30
                    horizontalAlignment: TextInput.AlignHCenter
                    font.bold: true
                    font.pixelSize: 15
                    // A proposed weight is grey until it is typed over or
                    // the step gets its reps; entering the field selects it,
                    // so typing replaces it
                    color: root.proposed.indexOf(stepItem.index) >= 0
                           ? Styles.TokenInterface.semantics.text_muted : Styles.TokenInterface.semantics.text_default
                    onActiveFocusChanged: if (activeFocus && root.proposed.indexOf(stepItem.index) >= 0) selectAll()
                    // In an empty line: how to type it whole
                    ToolTip.visible: activeFocus && stepItem.index === 0 && root.fresh && !root.notationMode
                                     && !(stepSuggestions.item && stepSuggestions.item.visible)
                    ToolTip.text: "„/“ nach dem Gewicht tippt die ganze Zeile, z. B. 70/3/2 80/2/2"
                    ToolTip.delay: 600
                    validator: KgValidator {}
                    text: root.stepValue(stepItem.index, "kg")
                    onTextEdited: {
                        root.typed(stepItem.index)
                        root.setStep(stepItem.index, "kg", Store.kgValue(text))
                        root.propose(stepItem.index)
                    }
                    // Arrow keys: next weight by the step from the settings,
                    // or through the earlier lines when they are offered
                    Keys.onUpPressed: (event) => {
                        if (stepSuggestions.item && stepSuggestions.item.visible)
                            stepSuggestions.item.handleKey(event)
                        else
                            stepBy(1)
                    }
                    Keys.onDownPressed: (event) => {
                        if (stepSuggestions.item && stepSuggestions.item.visible)
                            stepSuggestions.item.handleKey(event)
                        else
                            stepBy(-1)
                    }
                    Keys.onPressed: (event) => {
                        // "/" or a paste: the line as notation
                        if (event.text === "/" || event.matches(StandardKey.Paste)) {
                            root.startNotation(stepItem.index, kgField.text, event.text === "/" ? "/" : "")
                            if (event.matches(StandardKey.Paste))
                                notationField.paste()
                            event.accepted = true
                            return
                        }
                        if (stepSuggestions.item)
                            stepSuggestions.item.handleKey(event)
                    }
                    Loader {
                        id: stepSuggestions
                        active: stepItem.index === 0 && root.suggestions.length > 0
                        sourceComponent: SuggestionPopup {
                            field: kgField
                            prefix: true
                            active: root.fresh
                            suggestions: root.suggestions
                            // Replacing the steps removes this field, so later
                            onChosen: (item) => Qt.callLater(root.takeSuggestion, item.steps)
                        }
                    }
                    function stepBy(direction) {
                        const kg = Store.stepWeight(Store.kgValue(text), direction)
                        text = kg > 0 ? Store.kgText(kg) : ""
                        root.typed(stepItem.index)
                        root.setStep(stepItem.index, "kg", kg)
                        root.propose(stepItem.index)
                    }
                }
                RowLayout {
                    spacing: 1
                    TextField {
                        id: repsField
                        objectName: "reps" + stepItem.index
                        implicitWidth: 28
                        implicitHeight: 26
                        horizontalAlignment: TextInput.AlignHCenter
                        validator: IntValidator { bottom: 0; top: 99 }
                        text: root.stepValue(stepItem.index, "reps")
                        // Reps for a proposed weight take it as it is
                        onTextEdited: {
                            if ((parseInt(text) || 0) > 0)
                                root.typed(stepItem.index)
                            root.setStep(stepItem.index, "reps", parseInt(text) || 0)
                        }
                        Keys.onUpPressed: root.bump(repsField, stepItem.index, "reps", 1, 99)
                        Keys.onDownPressed: root.bump(repsField, stepItem.index, "reps", -1, 99)
                        ToolTip.visible: activeFocus
                        ToolTip.text: "SG: Wiederholungen pro Satz (↑ / ↓)"
                    }
                    TextField {
                        id: setsField
                        objectName: "sets" + stepItem.index
                        implicitWidth: 28
                        implicitHeight: 26
                        horizontalAlignment: TextInput.AlignHCenter
                        validator: IntValidator { bottom: 0; top: 99 }
                        text: root.stepValue(stepItem.index, "sets")
                        onTextEdited: {
                            if ((parseInt(text) || 0) > 0)
                                root.typed(stepItem.index)
                            root.setStep(stepItem.index, "sets", parseInt(text) || 0)
                        }
                        Keys.onUpPressed: root.bump(setsField, stepItem.index, "sets", 1, 99)
                        Keys.onDownPressed: root.bump(setsField, stepItem.index, "sets", -1, 99)
                        ToolTip.visible: activeFocus
                        ToolTip.text: "ANZ: Anzahl Sätze, leer: 1 Satz (↑ / ↓)"
                    }
                    TextField {
                        id: failedField
                        objectName: "failed" + stepItem.index
                        visible: root.actual
                        implicitWidth: 24
                        implicitHeight: 26
                        horizontalAlignment: TextInput.AlignHCenter
                        validator: IntValidator { bottom: 0; top: 9 }
                        text: root.stepValue(stepItem.index, "failed")
                        onTextEdited: {
                            if ((parseInt(text) || 0) > 0)
                                root.typed(stepItem.index)
                            root.setStep(stepItem.index, "failed", parseInt(text) || 0)
                        }
                        Keys.onUpPressed: root.bump(failedField, stepItem.index, "failed", 1, 9)
                        Keys.onDownPressed: root.bump(failedField, stepItem.index, "failed", -1, 9)
                        ToolTip.visible: activeFocus
                        ToolTip.text: "UG: ungültige Versuche (↑ / ↓)"
                    }
                }
            }
        }
    }
}

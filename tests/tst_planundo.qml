import QtQuick
import QtTest
import QtQuick.Controls
import Trainingsplaner

// Undo in the plans: each change to the ITP, the RO and the Laststufen is
// one step, kept per plan, and Ctrl+Z in a cell takes back the last one
Item {
    width: 1200
    height: 800

    PlanningPage {
        id: page
        anchors.fill: parent
        choosesAthlete: false
    }

    TestCase {
        name: "PlanUndo"
        when: windowShown

        property string max
        property string eva

        function initTestCase() {
            max = Store.saveAthlete({ lastName: "Rückschritt", firstName: "Max", sex: 1 })
            eva = Store.saveAthlete({ lastName: "Rückschritt", firstName: "Eva", sex: 2 })
        }
        function cleanupTestCase() {
            Store.removeAthlete(max)
            Store.removeAthlete(eva)
            compare(Plan.undoLabel(max), "")
        }
        function init() {
            page.roMode = false
            page.athleteId = max
            page.ownFrom = Plan.mondayFromLabel("10/2031")
            page.ownWeeks = 4
            page.chooseMaz("")
            page.showTab("itp")
        }

        function grid() { return findChild(page, "itpGrid") }
        function at(r, c) {
            const m = grid().model
            return m.data(m.index(r, c), Qt.DisplayRole)
        }
        function put(r, c, text) {
            const m = grid().model
            verify(m.setData(m.index(r, c), text, Qt.UserRole + 1))
        }

        function test_cells() {
            put(0, 0, "20")
            put(0, 0, "24")
            compare(Plan.undoLabel(max), "TÜ 1 WH, Woche 10/2031")
            compare(Plan.undo(max).exercise, 1)
            compare(at(0, 0), "20")
            Plan.undo(max)
            compare(at(0, 0), "")
            Plan.redo(max)
            compare(at(0, 0), "20")
            // A new change ends what could be redone
            put(1, 0, "30")
            compare(Plan.redoLabel(max), "")
            // The same value again is no step
            const before = Plan.undoLabel(max)
            put(0, 0, "20")
            compare(Plan.undoLabel(max), before)
            Plan.undo(max)
            Plan.undo(max)
            compare(at(0, 0), "")
            compare(Plan.undoLabel(max), "")
        }

        // The buttons follow every change, also while the plan stays shown
        function test_labelsFollow() {
            compare(page.undoLabel, "")
            put(0, 0, "20")
            verify(page.undoLabel !== "")
            verify(findChild(page, "planUndo").enabled)
            Plan.undo(max)
            compare(page.undoLabel, "")
            verify(page.redoLabel !== "")
        }

        // One athlete's steps stay apart from another's
        function test_perPlan() {
            put(0, 0, "20")
            page.athleteId = eva
            compare(page.undoLabel, "")
            put(0, 0, "50")
            Plan.undo(eva)
            page.athleteId = max
            compare(at(0, 0), "20")
            verify(page.undoLabel !== "")
            Plan.undo(max)
        }

        function test_scaleAndTemplate() {
            put(0, 0, "20")
            put(1, 2, "100")
            put(1, 0, "10")
            Plan.setPlannedSteps(max, 1, page.ownFrom, "80/3/2 85/3/2")
            compare(Plan.scaleTargets({ owner: max, from: page.ownFrom, to: Store.addWeeks(page.ownFrom, 3),
                                        exercises: [1], wh: true, mhg: true, bw: true, percent: 50 }), 2)
            compare(at(0, 0), "10")
            compare(Plan.undoLabel(max), "Skalieren auf 50 %")
            Plan.undo(max)
            compare(at(0, 0), "20")
            compare(at(1, 2), "100")
            // An empty plan over it: targets and steps come back
            Plan.copyPlan(eva, page.ownFrom, max, page.ownFrom, 4)
            compare(at(0, 0), "")
            compare(Plan.plannedSteps(max, 1, page.ownFrom, 1)[0].text, "")
            Plan.undo(max)
            compare(at(0, 0), "20")
            compare(Plan.plannedSteps(max, 1, page.ownFrom, 1)[0].text, "80/3/2 85/3/2")
            while (Plan.undoLabel(max) !== "")
                Plan.undo(max)
            compare(at(0, 0), "")
            compare(Plan.plannedSteps(max, 1, page.ownFrom, 1)[0].text, "")
        }

        // Undoing a weight step shows it in Laststufen
        function test_stepsAreShown() {
            Plan.setPlannedSteps(max, 3, page.ownFrom, "90/2/2")
            const tabs = findChild(page, "planningTabs")
            compare(tabs.currentIndex, 1)
            page.undo()
            compare(tabs.currentIndex, 2)
            compare(Plan.plannedSteps(max, 3, page.ownFrom, 1)[0].text, "")
        }

        function test_ctrlZInACell() {
            const table = findChild(page, "itpTable")
            waitForRendering(table)
            const editor = (r, c) => { const i = table.itemAtCell(Qt.point(c, r)); return i ? i.editor : null }
            table.focusCell(0, 0)
            tryVerify(() => editor(0, 0) && editor(0, 0).activeFocus)
            keyClick(Qt.Key_1)
            keyClick(Qt.Key_8)
            keyClick(Qt.Key_Down)
            tryVerify(() => editor(1, 0) && editor(1, 0).activeFocus)
            compare(at(0, 0), "18")
            keyClick(Qt.Key_Z, Qt.ControlModifier)
            compare(at(0, 0), "")
            // The cell keeps the focus
            tryVerify(() => editor(1, 0) && editor(1, 0).activeFocus)
            keyClick(Qt.Key_Y, Qt.ControlModifier)
            compare(at(0, 0), "18")
            // What is typed and not saved yet is the field's own
            tryVerify(() => editor(1, 0) && editor(1, 0).activeFocus)
            keyClick(Qt.Key_5)
            keyClick(Qt.Key_Z, Qt.ControlModifier)
            compare(at(0, 0), "18")
            compare(editor(1, 0).text, "")
            Plan.undo(max)
        }

        // Laststufen: Tab goes on to the next week, and a text that cannot
        // be read stays until it is put right
        function test_stepsTypedOnAndOn() {
            page.showTab("laststufen")
            const list = findChild(page, "stepsList")
            const field = i => findChild(list, "steps" + i)
            const type = text => { for (const ch of text) keyClick(ch) }
            const stored = () => Plan.plannedSteps(max, page.stepsOf, page.ownFrom, 3).map(r => r.text)
            tryVerify(() => field(2) !== null)
            waitForRendering(list)
            mouseClick(field(0))
            type("80/3/2")
            keyClick(Qt.Key_Tab)
            verify(field(1).activeFocus)
            type("60/a")
            keyClick(Qt.Key_Tab)
            verify(field(2).activeFocus)
            verify(field(1).error)
            type("70/2/2")
            keyClick(Qt.Key_Tab)
            compare(stored(), ["80/3/2", "", "70/2/2"])
            // The other week's save left it, and the message with it
            compare(field(1).text, "60/a")
            const label = Plan.plannedSteps(max, 1, page.ownFrom, 2)[1].label
            verify(findChild(page, "stepsError").text.indexOf(label) === 0)
            mouseClick(field(1))
            field(1).selectAll()
            type("60/2")
            keyClick(Qt.Key_Tab)
            compare(stored(), ["80/3/2", "60/2/1", "70/2/2"])
            compare(findChild(page, "stepsError").text, "")
            compare(field(1).text, "60/2/1")

            // Other weeks: the rows are new, the text that went is named
            mouseClick(field(1)); field(1).selectAll(); type("x")
            keyClick(Qt.Key_Tab)
            const from = page.ownFrom
            page.ownFrom = Store.addWeeks(from, 10)
            tryVerify(() => field(1) !== null && field(1).text === "")
            verify(findChild(page, "stepsError").text.endsWith("): x"))
            page.ownFrom = from
            while (Plan.undoLabel(max) !== "")
                Plan.undo(max)
        }

        // Another MAZ or athlete changes the plan, its start and its length
        // one after the other: the text that went is still named
        function test_stepsLostWithThePlan() {
            const maz = (name, from, to) => {
                const id = Plan.saveMaz({ name: name, shortName: name, sex: 0, from: from, to: to }).id
                Plan.saveMazAthlete({ mazId: id, athleteId: max, targetSnatch: 100, targetCleanJerk: 120 })
                return id
            }
            const a = maz("Kurz", "10/2035", "12/2035"), b = maz("Lang", "20/2035", "29/2035")
            page.showTab("laststufen")
            page.chooseMaz(a)
            const field = i => findChild(findChild(page, "stepsList"), "steps" + i)
            const error = findChild(page, "stepsError")
            for (const change of [() => page.chooseMaz(b), () => page.athleteId = eva]) {
                tryVerify(() => field(1) !== null)
                mouseClick(field(1))
                keyClick("x")
                keyClick(Qt.Key_Tab)
                verify(field(1).error)
                change()
                verify(error.text.endsWith("): x"), error.text)
                wait(0)
                verify(error.text.endsWith("): x"), error.text)
            }
            // The next change has nothing to tell
            page.athleteId = max
            compare(error.text, "")
            page.chooseMaz("")
            Plan.removeMaz(a)
            Plan.removeMaz(b)
        }

        // A MAZ made longer: its plans show the new weeks at once
        function test_mazChanges() {
            const m = { name: "Wächst", shortName: "W", sex: 0, from: "10/2033", to: "12/2033" }
            const id = Plan.saveMaz(m).id
            Plan.saveMazAthlete({ mazId: id, athleteId: max, targetSnatch: 100, targetCleanJerk: 120 })
            page.showTab("itp")
            page.chooseMaz(id)
            compare(page.weeks, 3)
            compare(Plan.saveMaz(Object.assign({ id: id }, m, { from: "09/2033", to: "20/2033" })).error, "")
            compare(Plan.maz(id).weeks, 12)
            compare(page.weeks, 12)
            compare(page.fromMonday, Plan.maz(id).fromMonday)
            compare(findChild(page, "itpGrid").weeks, 12)
            page.chooseMaz("")
            Plan.removeMaz(id)
        }

        // Another athlete's plan that cannot be stored: the program says so
        function test_templateFails() {
            put(0, 0, "20")
            page.showTab("itp")
            page.chooseMaz("")
            const dialog = findChild(page, "templateDialog"), error = findChild(page, "templateError")
            dialog.open()
            tryCompare(dialog, "opened", true)
            findChild(dialog.contentItem, "templateAthlete").currentIndex = 0
            testDatabase.setReadOnly(true)
            dialog.accept()
            testDatabase.setReadOnly(false)
            tryCompare(error, "opened", true)
            compare(at(0, 0), "20")
            error.close()
            tryCompare(error, "visible", false)
            Plan.undo(max)
        }

        // A proposal taken in the last week, where the field stays: what
        // changes there later is shown, and not written over on leaving
        function test_proposalInLastWeek() {
            const id = Plan.saveMaz({ name: "Letzte", shortName: "L", sex: 0, from: "10/2034", to: "11/2034" }).id
            Plan.saveMazAthlete({ mazId: id, athleteId: max, targetSnatch: 100, targetCleanJerk: 120 })
            const last = Store.addWeeks(Plan.maz(id).fromMonday, 1)
            Plan.setWeekTarget({ owner: Plan.roOwner(id), monday: last, exercise: 1, wh: 80 })
            page.showTab("itp")
            page.chooseMaz(id)
            const table = findChild(page, "itpTable")
            waitForRendering(table)
            const editor = (r, c) => { const i = table.itemAtCell(Qt.point(c, r)); return i ? i.editor : null }
            table.focusCell(1, 0)
            tryVerify(() => editor(1, 0) && editor(1, 0).activeFocus)
            keyClick(Qt.Key_Return, Qt.ControlModifier)
            compare(Plan.itpForWeek(max, last, 1).wh, 80)
            Plan.scaleTargets({ owner: max, from: last, to: last, exercises: [1], wh: true, percent: 50 })
            compare(editor(1, 0).text, "40")
            table.focusCell(0, 0)
            compare(Plan.itpForWeek(max, last, 1).wh, 40)
            page.chooseMaz("")
            Plan.removeMaz(id)
            while (Plan.undoLabel(max) !== "")
                Plan.undo(max)
        }
    }
}

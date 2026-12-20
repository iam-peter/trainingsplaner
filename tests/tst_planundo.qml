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
    }
}

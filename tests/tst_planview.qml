import QtQuick
import QtTest
import QtQuick.Controls
import Trainingsplaner

// The ITP and the RO as a report to print: a row per week with the old
// program's columns, the averages of the phases and the note
Item {
    id: window
    width: 1400
    height: 900

    ItpModel { id: itp; weeks: 6; exercises: [1, -1, -6] }

    PlanViewDialog { id: dialog }

    TestCase {
        name: "PlanView"
        when: windowShown

        property string athlete
        property string mazId
        property string w1

        function initTestCase() {
            athlete = Store.saveAthlete({ lastName: "Ansicht", firstName: "Anna", sex: 2 })
            mazId = Plan.saveMaz({ name: "Druck-MAZ", shortName: "DM", sex: 2, from: "10/2032", to: "15/2032",
                                   buildUp: "12/2032", peakPhase: "14/2032", note: "Höhe beachten" }).id
            Plan.saveMazAthlete({ mazId: mazId, athleteId: athlete, targetSnatch: 80, targetCleanJerk: 100,
                                  note: "Knie schonen" })
            w1 = Plan.maz(mazId).fromMonday
            itp.owner = athlete
            itp.fromMonday = w1
            // Columns: 1 WH, MHG, BW, K1, K6, K1-7, K1-5, Bel., WK, Tr.-Wo.
            const put = (r, c, v) => verify(itp.setData(itp.index(r, c), v, Qt.UserRole + 1))
            put(0, 0, "20"); put(0, 1, "62,5"); put(0, 2, "70")
            put(0, 3, "100"); put(0, 4, "20"); put(1, 3, "200")
            put(2, 3, "300"); put(4, 3, "90")
            put(0, 7, "h"); put(5, 8, "HWK")
        }
        function cleanupTestCase() {
            Plan.removeMaz(mazId)
            Store.removeAthlete(athlete)
        }

        function tables(r) { return r.blocks.filter(b => b.kind === "table").map(b => b.rows.map(row => row.map(c => c.t))) }
        function notes(r) { return r.blocks.filter(b => b.kind !== "table").map(b => b.text).join("\n") }

        function test_itp() {
            const r = Plan.planReport({ owner: athlete, mazId: mazId, exercises: [1, 3, -1, -6] })
            compare(r.title, "Individueller Trainingsplan (6 Wochen)")
            const [weeks, phases] = tables(r)
            // Exercise 3 has no target and no columns
            compare(weeks[0], ["Tr.-Wo.", "Datum", "KW", "Bel.", "LG/WK", "1 WH", "1 MHG", "1 BW", "K1 WH", "K6 WH", "K1-7", "K1-5"])
            compare(weeks.length, 7)
            compare(weeks[1], ["6", Store.weekLabel(w1) && "01.03.2032", "10", "h", "", "20", "62,5", "70", "100", "20", "120", "100"])
            // A week without a target is empty, not 0
            compare(weeks[2].slice(5), ["", "", "", "200", "", "200", "200"])
            compare(weeks[6][0], "1")
            compare(weeks[6][4], "HWK")
            // Of the weeks with a value: (120 + 200) / 2, one week, one week
            compare(phases, [["WH je Woche", "Wo", "K1-7", "K1-5"], ["GLP", "2", "160", "150"], ["ABP", "2", "300", "300"],
                             ["LAP", "2", "90", "90"], ["MAZ", "6", "178", "173"]])
            const text = notes(r)
            verify(text.indexOf("Bemerkung: Knie schonen") >= 0)
            verify(text.indexOf("erstellt am ") >= 0)
            verify(text.indexOf("Druck-MAZ") >= 0)
        }

        function test_ro() {
            const r = Plan.planReport({ owner: Plan.roOwner(mazId), mazId: mazId, exercises: [1] })
            compare(r.title, "Rahmenorientierung (6 Wochen)")
            verify(notes(r).indexOf("Bemerkung: Höhe beachten") >= 0)
            verify(notes(r).indexOf("% der Zielleistung") >= 0)
        }

        function test_ownWeeks() {
            const r = Plan.planReport({ owner: athlete, mazId: "", from: w1, weeks: 2, exercises: [1, -1] })
            const [weeks, phases] = tables(r)
            compare(weeks.length, 3)
            compare(weeks[1][0], "")
            compare(phases[1], ["Zeitraum", "2", "160", "150"])
            compare(Plan.planReport({ owner: "", mazId: "" }).blocks.length, 0)
        }

        function test_dialog() {
            dialog.owner = athlete
            dialog.mazId = mazId
            dialog.exercises = [3]
            dialog.show()
            tryCompare(dialog, "opened", true)
            const view = findChild(dialog.contentItem, "planView")
            tryVerify(() => view.hasReport)
            compare(tables(view.report)[0][0].length, 7)
            findChild(dialog.contentItem, "planViewAll").checked = true
            tryVerify(() => tables(view.report)[0][0].length === 12)
            dialog.close()
        }
    }
}

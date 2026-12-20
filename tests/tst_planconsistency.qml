import QtQuick
import QtTest
import Trainingsplaner

// One ITP in every view that shows it: the same reps of K1-7, also when
// only some complexes have a target of their own, and no view keeps old
// figures after a value typed in the grid
Item {
    id: w
    width: 1200
    height: 800

    ItpModel { id: model }
    ReportView {
        id: report
        anchors.fill: parent
        request: ({ athleteId: tests.athlete, mazId: tests.maz, basis: "T", reference: "kg" })
        build: r => Analysis.individual(r)
    }

    TestCase {
        id: tests
        name: "PlanConsistency"
        when: windowShown

        property string athlete: ""
        property string maz: ""
        property string monday: ""
        readonly property string second: monday !== "" ? Store.addWeeks(monday, 1) : ""

        function initTestCase() {
            athlete = Store.saveAthlete({ lastName: "Einklang", firstName: "Eva", sex: 2 })
            maz = Plan.saveMaz({ name: "Einklang-MAZ", shortName: "EM", sex: 2, from: "10/2036", to: "12/2036" }).id
            verify(Plan.saveMazAthlete({ mazId: maz, athleteId: athlete, targetSnatch: 80, targetCleanJerk: 100 }))
            monday = Plan.maz(maz).fromMonday
            for (const m of [monday, second]) {
                // K1, K5, K6
                verify(Plan.setWeekTarget({ owner: athlete, monday: m, exercise: 1, wh: 12, mhg: 60, bw: 70 }))
                verify(Plan.setWeekTarget({ owner: athlete, monday: m, exercise: 19, wh: 10, mhg: 90, bw: 100 }))
                verify(Plan.setWeekTarget({ owner: athlete, monday: m, exercise: 22, wh: 8, mhg: 70, bw: 75 }))
            }
            model.owner = athlete
            model.fromMonday = monday
            model.weeks = 3
            model.mazId = maz
            model.exercises = [1, 19, 22, -1]
            // The second week's K1 has its own target: 20 instead of 12
            verify(model.setData(model.index(1, columnOf("K1")), "20", Qt.UserRole + 1))
        }

        function cleanupTestCase() {
            Plan.removeMaz(maz)
            Store.removeAthlete(athlete)
        }

        function columnOf(title) {
            for (let c = 0; c < model.columnCount(); ++c) {
                if (model.columnInfo(c).title === title)
                    return c
            }
            fail("no column " + title)
        }

        function cell(row, title) {
            return model.data(model.index(row, columnOf(title)), Qt.DisplayRole)
        }

        function tables(r) {
            return r.blocks.filter(b => b.kind === "table").map(b => b.rows.map(q => q.map(c => c.t)))
        }

        function test_complexesEverywhere() {
            // Reps of K1-7 and K1-5 in the two weeks
            const k17 = [30, 38], k15 = [22, 30]
            for (let i = 0; i < 2; ++i) {
                compare(cell(i, "K1-7"), String(k17[i]))
                compare(cell(i, "K1-5"), String(k15[i]))
                compare(Store.weekContext(athlete, Store.addWeeks(monday, i)).target.k17.wh, k17[i])
            }
            compare(Array.from(Plan.loadCourse(athlete, maz, "", 0, 1, "kg").target.wh).slice(0, 2), k17)

            const view = tables(Plan.planReport({ owner: athlete, mazId: maz, exercises: [1, 19, 22] }))
            compare(view[0].slice(1, 3).map(r => r.slice(-2)), [["30", "22"], ["38", "30"]])

            const own = tables(Analysis.individual({ athleteId: athlete, mazId: maz, basis: "T", reference: "kg",
                                                     groups: true, summary: true }))[0]
            const wh = own[0].indexOf("Wh")
            compare(own.find(r => r[0] === "K1-7")[wh], "68")
            compare(own.find(r => r[0] === "K1-5")[wh], "52")
            compare(own.find(r => r[0] === "K1")[wh], "32")

            const group = tables(Analysis.group({ mazId: maz, mode: 0, itp: true, reference: "kg" }))
            compare(group[0][1][group[0][0].indexOf("Wh K1-7")], "68")
        }

        // A value typed in the grid reaches a report that was built before
        function test_gridEditReachesReports() {
            tryVerify(() => report.hasReport)
            const whOf = () => tables(report.report)[0][1][2]
            tryCompare(report, "stale", false)
            compare(whOf(), "12")
            report.visible = false
            verify(model.setData(model.index(0, columnOf("1")), "14", Qt.UserRole + 1))
            report.visible = true
            tryVerify(() => whOf() === "14")
            compare(cell(0, "K1-7"), "32")
            // Back again, in view this time
            verify(Object.keys(Plan.undo(athlete)).length > 0)
            model.reload()
            tryVerify(() => whOf() === "12")
            compare(cell(0, "K1-7"), "30")
        }
    }
}

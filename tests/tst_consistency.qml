import QtQuick
import QtTest
import Trainingsplaner

// One week with half kilos and failed reps: every view shows the same
// figures for it
TestCase {
    name: "Consistency"

    property string athlete: ""
    readonly property string monday: "2029-01-01"

    function initTestCase() {
        athlete = Store.saveAthlete({ lastName: "Gleich", firstName: "Gerd", sex: 0 })
        verify(athlete !== "")
        // 5 of 6 at 62.5, 1 of 2 at 67.5, none at 72.5; then 4 at 60:
        // WH 10, 620 kg, MHG 62, BW 67.5
        verify(Store.saveSession(athlete, monday, "I", { day: 1, number: 1, entries: [
            { kind: 0, exercise: 1, steps: [{ kg: 62.5, reps: 3, sets: 2, failed: 1 },
                                            { kg: 67.5, reps: 1, sets: 2, failed: 1 },
                                            { kg: 72.5, reps: 1, sets: 1, failed: 1 }] }] }))
        verify(Store.saveSession(athlete, monday, "I", { day: 3, number: 1, entries: [
            { kind: 0, exercise: 1, steps: [{ kg: 60, reps: 2, sets: 2, failed: 0 }] }] }))
    }

    function cleanupTestCase() {
        Store.removeAthlete(athlete)
    }

    function figures(s) {
        return [s.wh, s.mhg, s.bw]
    }

    function test_sameFiguresEverywhere() {
        const all = [10, 62, 67.5]
        const week = Store.week(athlete, monday, "I")
        compare(week.k17, "K1-7: 10Wh / 62kg / 0,6t")
        compare(week.groups[0].lines.length, 1)
        verify(/10 +62 +67,5 +1\/2/.test(week.groups[0].lines[0]), week.groups[0].lines[0])

        compare(figures(Store.weekStats(athlete, monday, "I", 0, 0, [])["1"]), all)
        compare(figures(Store.weekContext(athlete, Store.addWeeks(monday, 1)).previous.k17), all)
        const trend = Store.exerciseTrend(athlete, monday, "I", 1, 1)
        compare([trend.wh[0], trend.mhg[0], trend.bw[0]], all)
        const series = Analysis.series({ athleteId: athlete, from: Store.weekLabel(monday), weeks: 1, basis: "I",
                                         exercise: 1, volume: 1 })
        compare([series.wh[0], series.mhg[0], series.bw[0]], all)
        const course = Plan.loadCourse(athlete, "", monday, 1, 1, "kg").actual
        compare([course.wh[0], course.mhg[0], course.bw[0]], all)

        const report = Analysis.individual({ athleteId: athlete, from: Store.weekLabel(monday), weeks: 1, basis: "I",
                                             competitionWeeks: true, loadExercise: 1 })
        const tables = report.blocks.filter(b => b.kind === "table").map(b => b.rows.map(r => r.map(c => c.t)))
        compare(tables[0].slice(1, 4).map(r => r[2]), ["10", "62", "67,5"])
        // The reps per weight add up to the same WH
        const load = tables[1]
        compare(load.slice(1, 4).map(r => [r[0], r[2], r[3]]),
                [["67,5", "1/1/-1", "1"], ["62,5", "5/3/-1", "5"], ["60", "4/2", "4"]])
        // The week's figures under them
        compare(["Wh", "Mhg", "BW"].map(n => load.find(r => r[0] === n)[2]), ["10", "62", "67,5"])
    }

    function test_historyNamesFailedReps() {
        const uses = Store.exerciseHistory(athlete, monday, "I", 1, 1)
        compare(uses.length, 2)
        compare(uses[1].steps, "62,5/3/2/1  67,5/1/2/1  72,5/1/1/1")
        compare(uses[0].steps, "60/2/2")
        compare(uses[0].wh + uses[1].wh, 10)
    }
}

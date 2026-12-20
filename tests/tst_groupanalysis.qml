import QtQuick
import QtTest
import Trainingsplaner

// The group analysis with the old program's tables: volume in the main
// exercises, complexes and abilities, the intensity, and the weekly tables
// with the RO first and the mean last
TestCase {
    name: "GroupAnalysis"

    property string anna
    property string bea
    property string mazId
    property string w1
    property string w2

    function initTestCase() {
        anna = Store.saveAthlete({ lastName: "Gruppe", firstName: "Anna", sex: 2 })
        bea = Store.saveAthlete({ lastName: "Gruppe", firstName: "Bea", sex: 2 })
        mazId = Plan.saveMaz({ name: "Gruppen-MAZ", sex: 2, from: "10/2033", to: "11/2033" }).id
        w1 = Plan.maz(mazId).fromMonday
        w2 = Store.addWeeks(w1, 1)
        // Bea is in the lower class and comes first
        Plan.saveMazAthlete({ mazId: mazId, athleteId: anna, weightClass: 71, targetSnatch: 80, targetCleanJerk: 100 })
        Plan.saveMazAthlete({ mazId: mazId, athleteId: bea, weightClass: 59, targetSnatch: 50, targetCleanJerk: 60 })
        // Anna: week 1 snatch 10 at 60, front squat 10 at 90; week 2 power
        // snatch 10 at 50, pull (K6) 10 at 70
        save(anna, w1, [[1, 60, 2, 5], [19, 90, 5, 2]])
        save(anna, w2, [[7, 50, 2, 5], [22, 70, 5, 2]])
        // Bea: week 1 snatch 20 at 40
        save(bea, w1, [[1, 40, 2, 10]])
        Plan.setWeekTarget({ owner: Plan.roOwner(mazId), monday: w1, exercise: 1, wh: 15, mhg: 70, bw: 85 })
        Plan.setWeekTarget({ owner: Plan.roOwner(mazId), monday: w1, exercise: -1, wh: 50 })
        Plan.setWeekTarget({ owner: Plan.roOwner(mazId), monday: w1, exercise: -6, wh: 10 })
        Plan.setWeekTarget({ owner: anna, monday: w1, exercise: 1, wh: 12, mhg: 60, bw: 70 })
        Plan.setWeekTarget({ owner: anna, monday: w1, exercise: -1, wh: 40 })
    }
    function cleanupTestCase() {
        Plan.removeMaz(mazId)
        Store.removeAthlete(anna)
        Store.removeAthlete(bea)
    }
    function save(athlete, monday, lines) {
        Store.saveSession(athlete, monday, "I", { day: 1, number: 1, entries: lines.map(
            l => ({ kind: 0, exercise: l[0], steps: [{ kg: l[1], reps: l[2], sets: l[3] }] })) })
    }
    function tables(p) {
        const r = Analysis.group(Object.assign({ mazId: mazId, mode: 0, exercise: 1, reference: "kg", competitionWeeks: true }, p))
        return r.blocks.filter(b => b.kind === "table").map(b => b.rows.map(row => row.map(c => c.t)))
    }
    function col(table, row, title) { return table[row][table[0].indexOf(title)] }

    function test_mainExercises() {
        const t = tables({})[1]
        compare(t.map(r => r[0]), ["Sportler", "Gruppe, Bea", "Gruppe, Anna", "Ø"])
        // Anna: 40 Wh in two weeks; snatch 5 a week = 25 %, 4 exercises
        compare(t[2].slice(0, 5), ["Gruppe, Anna", "1,0", "4", "5", "25"])
        compare(col(t, 2, "TÜ 19"), "5")
        compare(col(t, 2, "K1-7"), "20")
        // Bea did no squats: 0, and in the mean as 0
        compare(col(t, 1, "TÜ 19"), "0")
        compare(col(t, 3, "TÜ 19"), "3")
        compare(col(t, 3, "TÜ 1"), "8")
    }

    function test_complexes() {
        const t = tables({})[2]
        // K1, K2, K5, K6 each 5 a week of 20; K1-5 is 15 = 75 %
        compare(t[2].slice(1, 5), ["5", "25", "5", "25"])
        const k15 = t[0].indexOf("K1-5")
        // (600 + 900 + 500) kg in two weeks: 1,0 t; with the pulls 1,35 t
        compare(t[2].slice(k15, k15 + 3), ["15", "75", "1,0"])
        compare(t[2][k15 + 3], "20")
        verify(["1,3", "1,4"].indexOf(t[2][k15 + 4]) >= 0, t[2][k15 + 4])
    }

    function test_abilities() {
        const t = tables({})[3]
        // Anna: K1+K2 10; with K3 the same; K5+K6 10; snatch 1, 7, 22: 15
        compare(t[2].slice(1), ["10", "50", "10", "50", "10", "50", "15", "75", "5", "25"])
        compare(t[1].slice(1), ["10", "100", "10", "100", "0", "0", "10", "100", "0", "0"])
    }

    function test_intensity() {
        const kg = tables({})
        compare(kg[4][2].slice(0, 7), ["Gruppe, Anna", "60", "60", "2,0", "60", "60", "2,0"])
        const ziel = tables({ reference: "ziel" })[4]
        compare(ziel[2].slice(0, 4), ["Gruppe, Anna", "80/100", "75,0", "75,0"])
        compare(ziel[1].slice(0, 4), ["Gruppe, Bea", "50/60", "80,0", "80,0"])
        compare(ziel[3][2], "77,5")
        // Only the sets of exercises somebody did
        compare(kg.length, 6)
    }

    function test_weeklyVolume() {
        const t = tables({ mode: 1 })[0]
        compare(t, [["Sportler", "", "10.", "11.", "1)", "2)", "3)"],
                    ["RO", "Wh", "15", "", "15", "7,5", ""],
                    ["Gruppe, Bea", "Wh", "20", "", "20", "10,0", ""],
                    ["Gruppe, Anna", "Wh", "10", "", "10", "5,0", ""],
                    ["Ø", "Wh", "15", "", "15", "7,5", ""]])
        const k = tables({ mode: 1, complex: 17 })[0]
        compare(k[1], ["RO", "Wh", "60", "", "60", "30,0", ""])
        compare(k[3], ["Gruppe, Anna", "Wh", "20", "20", "40", "20,0", "0,0"])
        compare(tables({ mode: 1, complex: 15 })[0][3].slice(2, 5), ["20", "10", "30"])
    }

    // Bea trained but did no squats: 0 in the mean, as in the overview
    function test_weeklyVolumeCountsNothing() {
        const t = tables({ mode: 1, exercise: 19 })[0]
        compare(t.slice(1), [["Gruppe, Bea", "Wh", "", "", "0", "0,0", ""],
                             ["Gruppe, Anna", "Wh", "10", "", "10", "5,0", ""],
                             ["Ø", "Wh", "10", "", "5", "2,5", ""]])
        // Who has no data at all is not in it
        const cleo = Store.saveAthlete({ lastName: "Gruppe", firstName: "Cleo", sex: 2 })
        Plan.saveMazAthlete({ mazId: mazId, athleteId: cleo, weightClass: 81 })
        const c = tables({ mode: 1, exercise: 19 })[0]
        compare(c[3], ["Gruppe, Cleo", "Wh", "", "", "", "", ""])
        compare(c[4], ["Ø", "Wh", "10", "", "5", "2,5", ""])
        Plan.removeMazAthlete(mazId, cleo)
        Store.removeAthlete(cleo)
    }

    function test_weeklyIntensity() {
        const t = tables({ mode: 2, reference: "ziel" })[0]
        compare(t[1].slice(0, 3), ["RO (%)", "Mhg", "70,0"])
        compare(t[2].slice(0, 3), ["", "BW", "85,0"])
        compare(t[5].slice(0, 3), ["Gruppe, Anna", "Mhg", "75,0"])
        compare(t[6].slice(0, 3), ["", "BW", "75,0/2/5"])
        compare(t[7].slice(0, 3), ["Ø", "Mhg", "77,5"])
    }

    function test_itp() {
        const t = tables({ mode: 2, itp: true })[0]
        // Bea has no ITP
        compare(t[3][2], "")
        compare(t[5].slice(0, 3), ["Gruppe, Anna", "Mhg", "60"])
        compare(t[6][2], "70")
        compare(col(tables({ itp: true })[1], 2, "TÜ 1"), "6")
        compare(col(tables({ itp: true })[2], 2, "K1"), "20")
    }
}

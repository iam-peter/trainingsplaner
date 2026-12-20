import QtQuick
import QtTest
import Trainingsplaner

// The individual analysis with what the old program had beside the weekly
// figures: the complexes' shares and tonnage, the competitions under the
// weeks, all MAZ one below the other, and the figures under the Laststufen
TestCase {
    name: "IndividualTables"

    property string athlete
    property string first
    property string second
    property string w1

    function initTestCase() {
        athlete = Store.saveAthlete({ lastName: "Einzel", firstName: "Ina", sex: 2 })
        first = Plan.saveMaz({ name: "Früher", shortName: "FR", sex: 2, from: "8/2034", to: "9/2034" }).id
        second = Plan.saveMaz({ name: "Später", shortName: "SP", sex: 2, from: "10/2034", to: "11/2034" }).id
        for (const id of [first, second])
            Plan.saveMazAthlete({ mazId: id, athleteId: athlete, targetSnatch: 80, targetCleanJerk: 100,
                                  compSnatch: 50, compCleanJerk: 60 })
        w1 = Plan.maz(second).fromMonday
        // Week 1: snatch 10 at 60, front squat 10 at 90, pull (K6) 20 at 70
        save(w1, [[1, 60, 2, 5], [19, 90, 5, 2], [22, 70, 5, 4]])
        // Week 2: snatch 10 at 60 and 2 at 72
        save(Store.addWeeks(w1, 1), [[1, 60, 2, 5], [1, 72, 1, 2]])
        // Two weeks before: snatch 4 at 50
        save(Store.addWeeks(w1, -2), [[1, 50, 2, 2]])
        // On the Saturday of week 2
        const day = new Date(Store.addWeeks(w1, 1) + "T12:00:00")
        day.setDate(day.getDate() + 5)
        compare(Store.saveCompetition({ athleteId: athlete, date: Qt.formatDate(day, "yyyy-MM-dd"), name: "Probe", type: 0,
                                        bodyWeight: "60", snatch: [70, 0, 0], cleanJerk: [90, 0, 0] }, "", ""), "")
    }
    function cleanupTestCase() {
        Plan.removeMaz(first)
        Plan.removeMaz(second)
        Store.removeAthlete(athlete)
    }
    function save(monday, lines) {
        Store.saveSession(athlete, monday, "I", { day: 1, number: 1, entries: lines.map(
            l => ({ kind: 0, exercise: l[0], steps: [{ kg: l[1], reps: l[2], sets: l[3] }] })) })
    }
    function tables(p) {
        const r = Analysis.individual(Object.assign({ athleteId: athlete, mazId: second, basis: "I", reference: "kg",
                                                      groups: false, competitionWeeks: true, summary: false }, p))
        return r.blocks.filter(b => b.kind === "table").map(b => b.rows.map(row => row.map(c => c.t)))
    }
    function line(table, name, label) {
        const i = table.findIndex(r => r[0] === name)
        return table.slice(i, i + 9).find(r => r[1] === label).slice(2)
    }

    function test_complexSummary() {
        const t = tables({ groups: true, summary: true })[0]
        compare(t.map(r => r[0]), ["Komplex", "K1", "K5", "K6", "K1-5", "K1-7", "Reißen", "Stoßen"])
        const at = (name, title, n) => {
            const cols = t[0].map((c, i) => c === title ? i : -1).filter(i => i >= 0)
            return t.find(r => r[0] === name)[cols[n || 0]]
        }
        // 52 Wh in all, 32 of them in K1-5, 22 in K1
        compare(at("K1-7", "Wh"), "52")
        compare(at("K1", "% K1-5"), "69")
        compare(at("K1", "% K1-7"), "42")
        // K6 is not in K1-5; of the snatch exercises only the K1 ones are
        compare(at("K6", "% K1-5"), "")
        compare(at("K6", "% K1-7"), "38")
        compare(at("Reißen", "% K1-5"), "69")
        compare(at("Reißen", "% K1-7"), "81")
        // 600 + 900 + 1400 + 600 + 144 kg
        compare(at("K1-7", "t"), "3,6")
        compare(at("K1-7", "t/Wo"), "1,8")
        compare(at("K1-7", "Mhg"), "70")
        compare(at("K1-7", "TÜ"), "3")
        compare(at("K1-7", "Anw"), "2")
    }

    function test_complexWeeks() {
        const t = tables({ groups: true })[0]
        compare(line(t, "K1", "% K1-7").slice(0, 2), ["25", "100"])
        compare(line(t, "K1", "% K1-5").slice(0, 2), ["50", "100"])
        compare(line(t, "K1", "t").slice(0, 3), ["0,6", "0,7", "1,3"])
        compare(line(t, "K1-5", "Wh").slice(0, 3), ["20", "12", "32"])
    }

    function test_competitions() {
        const t = tables({})[0]
        const i = t.findIndex(r => r[0] === "WK")
        compare(t.slice(i), [["WK", "R", "", "70", "70", "", ""], ["", "S", "", "90", "90", "", ""],
                             ["", "ZK", "", "160", "160", "", ""]])
        // Not in the summary, nor without a competition
        verify(!tables({ summary: true })[0].some(r => r[0] === "WK"))
        verify(!tables({ mazId: first })[0].some(r => r[0] === "WK"))
    }

    function test_allMaz() {
        const [, results, t] = tables({ allMaz: true })
        compare(results[1], ["SP", "10/2034–11/2034", "2", "70", "90", "160"])
        compare(results[2], ["FR", "8/2034–9/2034", "2", "", "", ""])
        compare(t[0], ["TÜ", "MAZ", "Wh", "Wh/Wo", "Mhg max", "Mhg", "BW", "BW 30"])
        // Week 2: (600 + 144) / 12 = 62
        compare(t[1], ["1 Reißen WKÜ", "SP", "22", "11,0", "62", "61", "72", "61"])
        compare(t[2], ["", "FR", "4", "2,0", "50", "50", "50", "50"])
        const k = tables({ allMaz: true, groups: true, summary: true })[2]
        compare(k[0], ["Komplex", "MAZ", "Wh", "Wh/Wo", "Mhg", "t"])
        compare(k[1].slice(0, 3), ["K1", "SP", "22"])
        compare(k[k.length - 1][0], "Stoßen")
    }

    function test_loadTable() {
        const t = tables({ loadExercise: 1 })[1]
        compare(t[0], ["kg", "%", "10.", "11.", "1)", "2)", "3)"])
        compare(t[1], ["72", "90", "", "2/1", "2", "", ""])    // of the target of 80 kg
        compare(t[2].slice(0, 5), ["60", "75", "10/2", "10/2", "20"])
        compare(t.find(r => r[0] === "SG").slice(2), ["2,0", "1,7", "", "1,8", "-0,3"])
        compare(t.find(r => r[0] === "Mhg %").slice(2, 5), ["75", "78", "78"])
        compare(t.find(r => r[0] === "BW").slice(2, 5), ["60", "72", "72"])
        // Against the result the MAZ started from
        compare(tables({ loadExercise: 1, reference: "wk" })[1][1][1], "144")
        // Without a MAZ against the heaviest weight
        const own = tables({ loadExercise: 1, mazId: "", from: "10/2034", weeks: 2 })[1]
        compare(own[1].slice(0, 2), ["72", "100"])
    }
}

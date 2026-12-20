import QtQuick
import QtTest
import Trainingsplaner

Item {
    id: window
    width: 1200
    height: 800

    CompetitionsPage { id: page; anchors.fill: parent }

    TestCase {
        name: "Competitions"
        when: windowShown

        function test_enterAttemptsWithSpace() {
            page.athleteId = "test_tina"
            page.edit(null)
            page.edit(null)
            const s1 = findChild(page, "snatch0"), s2 = findChild(page, "snatch1")
            const c1 = findChild(page, "cleanJerk0")
            waitForRendering(page)
            mouseClick(s1); keyClick("7"); keyClick("0")
            mouseClick(s2); keyClick("7"); keyClick("3"); keyClick(Qt.Key_Space)   // invalid
            compare(s2.value, -73)
            compare(s2.font.strikeout, true)
            mouseClick(c1); keyClick("9"); keyClick("0")
            page.save()
            compare(page.error, "")
            const list = Store.competitions("test_tina")
            verify(list.length >= 1)
            const c = list.find(x => x.date === Store.parseDate(Store.formatDate(Store.today())))
            compare(c.snatch[1], -73)
            compare(c.bestSnatch, 70)
            compare(c.total, 160)
            Store.removeCompetition("test_tina", c.date, c.time)
        }

        // A second competition never replaces one with results: not a new
        // one on its day, nor another one moved there
        function test_sameDayRefused() {
            const a = Store.saveAthlete({ lastName: "Doppel", firstName: "Dora", sex: 1 })
            const b = Store.saveAthlete({ lastName: "Doppel", firstName: "Doris", sex: 1 })
            const full = { athleteId: a, date: "2031-03-07", name: "DM", type: 1, snatch: [80, 0, 0], cleanJerk: [100, 0, 0] }
            compare(Store.saveCompetition(full, "", ""), "")
            page.athleteId = a
            page.edit(null)
            findChild(page, "dateField").text = "07.03.2031"
            findChild(page, "competitionName").text = "Pokal"
            page.dirty = true
            verify(!page.leave())
            verify(page.error.indexOf("DM") > 0, page.error)
            compare(Store.competitions(a).map(c => c.total), [180])

            // Another athlete chosen elsewhere: the form stays and says whose
            page.athleteId = b
            verify(page.dirty)
            verify(page.error.indexOf("Doppel, Dora") === 0, page.error)
            compare(Store.competitions(b).length, 0)
            // Corrected, it is saved for that one, and the form is free
            const time = findChild(page, "timeField")
            time.text = "18:00"
            page.save()
            compare(page.error, "")
            compare(Store.competitions(a).length, 2)
            compare(page.formAthlete, b)
            compare(findChild(page, "competitionName").text, "")
            verify(page.leave())
            Store.removeCompetition(a, "2031-03-07", "18:00")

            page.athleteId = a
            page.edit(null)
            findChild(page, "dateField").text = "07.03.2031"
            findChild(page, "competitionName").text = "Pokal"
            page.dirty = true

            // With a time it stands beside the other, and stays shown
            findChild(page, "timeField").text = "15:00"
            page.save()
            compare(page.error, "")
            compare(page.current.name, "Pokal")
            compare(Store.competitions(a).length, 2)

            // Moved onto the other's date and time: refused, both stay
            const moved = Object.assign({}, full, { name: "Pokal", snatch: [0, 0, 0], cleanJerk: [0, 0, 0] })
            verify(Store.saveCompetition(moved, "2031-03-07", "15:00") !== "")
            compare(Store.competitions(a).length, 2)
            // Saved in place, and moved to a free day
            compare(Store.saveCompetition(full, "2031-03-07", ""), "")
            compare(Store.saveCompetition(Object.assign({}, full, { date: "2031-03-08" }), "2031-03-07", ""), "")
            compare(Store.competitions(a).map(c => c.date), ["2031-03-08", "2031-03-07"])
            page.edit(null)
            Store.removeAthlete(a)
            Store.removeAthlete(b)
        }

        // The body weight with a comma or a point; what is no weight is
        // refused, not saved as none
        function test_bodyWeight() {
            const c = { athleteId: "test_tina", date: "2031-05-02", name: "Waage", type: 0 }
            const stored = () => Store.competitions("test_tina").find(x => x.date === "2031-05-02").bodyWeight
            for (const [text, kg] of [["63,4", 63.4], ["63.4", 63.4], ["63", 63], ["", 0]]) {
                compare(Store.saveCompetition(Object.assign({ bodyWeight: text }, c), "2031-05-02", ""), "")
                compare(stored(), kg)
            }
            Store.saveCompetition(Object.assign({ bodyWeight: "63,4" }, c), "2031-05-02", "")
            for (const text of ["63,4 kg", "abc", "-5", "634000", "nan"])
                verify(Store.saveCompetition(Object.assign({ bodyWeight: text }, c), "2031-05-02", "").indexOf("Körpergewicht") === 0, text)
            compare(stored(), 63.4)

            // An imported 60,95 kg stays so when only the name changes
            Store.saveCompetition(Object.assign({ bodyWeight: "60,95" }, c), "2031-05-02", "")
            page.athleteId = "test_tina"
            page.reload()
            page.edit(page.list.find(x => x.date === "2031-05-02"))
            findChild(page, "competitionName").text = "Waage 2"
            page.save()
            compare(page.error, "")
            compare(stored(), 60.95)
            Store.removeCompetition("test_tina", "2031-05-02", "")
        }

        // Moved or renamed in the month view while the form shows it:
        // saving changes that competition, not a copy on the old date
        function test_movedElsewhere() {
            const id = Store.saveAthlete({ lastName: "Umzug", firstName: "Uta", sex: 1 })
            Store.saveCompetition({ athleteId: id, date: "2031-03-07", name: "Pokal", type: 0 }, "", "")
            page.athleteId = id
            page.edit(page.list[0])
            compare(Store.saveCompetitionDate(id, "14.03.2031", 0, "Pokal neu", "", "2031-03-07", ""), "")
            compare(findChild(page, "dateField").text, "14.03.2031")
            compare(findChild(page, "competitionName").text, "Pokal neu")

            // With edits of its own, and while another page is shown
            findChild(page, "competitionName").text = "Pokal Ost"
            page.dirty = true
            page.visible = false
            compare(Store.saveCompetitionDate(id, "21.03.2031", 0, "Pokal neu", "", "2031-03-14", ""), "")
            page.visible = true
            verify(page.dirty)
            page.save()
            compare(page.error, "")
            compare(Store.competitions(id).map(c => c.date + c.name), ["2031-03-21Pokal Ost"])

            // Removed there: nothing of it is left to save
            Store.removeCompetition(id, "2031-03-21", "")
            compare(page.current, null)
            compare(findChild(page, "competitionName").text, "")
            Store.removeAthlete(id)
        }

        // The norm to draw: KET 2026 NK1 or PK, or the old program's table
        function test_normChoice() {
            const year = new Date().getFullYear()
            const id = Store.saveAthlete({ lastName: "Norm", firstName: "Nora", sex: 1, born: "01.03." + (year - 20) })
            Store.saveCompetition({ athleteId: id, date: year + "-03-07", name: "DM", type: 1, bodyWeight: "60,8",
                                    snatch: [80, 0, 0], cleanJerk: [100, 0, 0] }, "", "")
            // A later date without a result yet doesn't count
            Store.saveCompetition({ athleteId: id, date: year + "-12-20", name: "Liga", type: 3 }, "", "")
            const t = Store.competitionTrend(id, year, year, 0, [0, 1, 2, 3, 4, 5, 6])
            compare(t.norms.map(n => n.key), ["nk1", "pk", "winwota"])
            compare(t.norms[0].value, 181)   // NK1, 20 years, -61
            compare(t.norms[1].value, 196)   // PK
            compare(t.norms[2].value, 0)     // no old table loaded
            verify(t.norms[0].tip.indexOf("Klasse -61") >= 0)

            page.athleteId = id
            page.reloadTrend()
            const box = findChild(page, "normBox"), check = findChild(page, "showNorm")
            compare(box.displayText, "KET NK1: 181 kg")
            verify(check.enabled)
            box.currentIndex = 1
            compare(box.displayText, "KET PK: 196 kg")
            box.currentIndex = 2
            compare(box.displayText, "WinWoTA 2005: –")
            verify(!check.enabled)
            box.currentIndex = 0
            Store.removeAthlete(id)
        }
    }
}

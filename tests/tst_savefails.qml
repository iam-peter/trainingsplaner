import QtQuick
import QtTest
import Trainingsplaner

// A save the database refuses (the file locked, the disk full): the edits
// stay where they are with the reason, and go in once it works again.
Item {
    id: window
    width: 1300
    height: 900

    Component { id: weekComponent; WeekPage { anchors.fill: parent; choosesAthlete: false } }
    Component { id: mainComponent; Main {} }

    TestCase {
        name: "SaveFails"
        when: windowShown

        readonly property string monday: "2031-03-03"
        property string athlete

        function init() {
            athlete = Store.saveAthlete({ lastName: "Sperre", firstName: "Sina", sex: 1 })
            Store.saveSession(athlete, monday, "P", { day: 1, number: 1, note: "alt", entries: [
                { kind: 0, exercise: 1, steps: [{ kg: 50, reps: 3, sets: 2 }] } ] })
        }
        function cleanup() {
            testDatabase.setReadOnly(false)
            Store.removeAthlete(athlete)
        }

        function test_session() {
            const page = createTemporaryObject(weekComponent, window, { athleteId: athlete, monday: monday })
            page.openSession(1, 1)
            const editor = findChild(page, "sessionEditor")
            findChild(editor, "noteField").text = "neu"
            verify(editor.dirty)
            testDatabase.setReadOnly(true)
            verify(!editor.save())
            verify(editor.dirty)
            verify(editor.error.indexOf("Speichern fehlgeschlagen") === 0, editor.error)
            // No other session takes its place, and the panel stays open
            page.openSession(2, 1)
            compare(editor.day, 1)
            verify(!page.closePanel())
            compare(findChild(editor, "noteField").text, "neu")

            testDatabase.setReadOnly(false)
            verify(page.closePanel())
            compare(Store.session(athlete, monday, "P", 1, 1).note, "neu")
        }

        function test_exerciseWeek() {
            const page = createTemporaryObject(weekComponent, window, { athleteId: athlete, monday: monday })
            page.openExercise(1)
            const editor = findChild(page, "exerciseEditor")
            editor.addNewRow()
            findChild(editor, "row1").setSteps([{ kg: 60, reps: 2, sets: 1 }])
            editor.markChanged()
            testDatabase.setReadOnly(true)
            verify(!editor.save())
            verify(editor.dirty)
            verify(findChild(editor, "errorLabel").visible)
            testDatabase.setReadOnly(false)
            verify(editor.save())
            compare(editor.error, "")
            compare(Store.exerciseWeek(athlete, monday, "P", 1).rows.length, 2)
        }

        // The week's note: kept with its week, also when another is shown
        function test_weekNote() {
            const page = createTemporaryObject(weekComponent, window, { athleteId: athlete, monday: monday })
            const field = findChild(page, "weekNote")
            field.text = "Knie"
            page.noteDirty = true
            testDatabase.setReadOnly(true)
            verify(!page.saveNote())
            verify(findChild(page, "noteError").visible)
            page.monday = "2031-03-10"
            compare(field.text, "")
            page.monday = monday
            compare(field.text, "Knie")
            verify(!page.closePanel())
            page.monday = "2031-03-10"
            testDatabase.setReadOnly(false)
            verify(page.closePanel())
            compare(page.noteError, "")
            compare(Store.week(athlete, monday, "P").note, "Knie")
            compare(Store.week(athlete, "2031-03-10", "P").note, "")
        }

        // The program asks before it ends without them, and can end
        function test_closing() {
            const w = createTemporaryObject(mainComponent, null)
            const page = findChild(w, "weekPage")
            w.athlete = athlete
            page.monday = monday
            page.openSession(1, 1)
            const editor = findChild(page, "sessionEditor")
            findChild(editor, "noteField").text = "neu"
            testDatabase.setReadOnly(true)
            w.close()
            const ask = findChild(w, "discardConfirm")
            tryCompare(ask, "opened", true)
            verify(w.visible)
            ask.reject()
            tryCompare(ask, "visible", false)
            verify(w.visible)
            w.close()
            tryCompare(ask, "opened", true)
            ask.accept()
            tryCompare(w, "visible", false)
        }

        // The athlete's form says why and stays; a new athlete is added
        // once, and the program can still end
        function test_athlete() {
            const w = createTemporaryObject(mainComponent, null)
            findChild(w, "mainTabs").currentIndex = w.athletesTab
            const page = w.athletesPage
            page.select(athlete)
            const phone = findChild(page, "phoneField")
            phone.text = "0123"
            page.dirty = true
            testDatabase.setReadOnly(true)
            verify(!page.leave())
            verify(findChild(page, "saveError").visible)
            compare(phone.text, "0123")
            w.close()
            const ask = findChild(w, "discardConfirm")
            tryCompare(ask, "opened", true)
            ask.reject()
            tryCompare(ask, "visible", false)
            testDatabase.setReadOnly(false)
            verify(page.leave())
            compare(page.error, "")
            compare(Store.athletes.find(a => a.id === athlete).phone, "0123")
        }

        // Laststufen still being typed: kept, and the program can still
        // end. A text that cannot be read is the coach's to put right; one
        // that could not be stored goes in once it can, also out of view
        function test_steps() {
            const w = createTemporaryObject(mainComponent, null)
            w.athlete = athlete
            const tabs = findChild(w, "mainTabs"), ask = findChild(w, "discardConfirm")
            tabs.currentIndex = w.planningTab
            const page = w.planningPage
            page.showTab("laststufen")
            page.chooseMaz("")
            page.ownWeeks = 52
            const list = findChild(page, "stepsList")
            const field = () => findChild(list, "steps0")
            tryVerify(() => list.itemAtIndex(0) !== null) // laid out
            field().text = "80/x"
            w.close()
            verify(w.visible)
            verify(!ask.visible)
            field().text = "80/3/2"
            testDatabase.setReadOnly(true)
            tabs.currentIndex = w.weekTab
            w.close()
            tryCompare(ask, "opened", true)
            compare(tabs.currentIndex, w.planningTab)
            compare(field().text, "80/3/2")
            ask.reject()
            tryCompare(ask, "visible", false)
            list.positionViewAtIndex(51, ListView.End)
            tryVerify(() => list.itemAtIndex(0) === null)
            testDatabase.setReadOnly(false)
            w.close()
            tryCompare(w, "visible", false)
            verify(!ask.visible)
            verify(!page.saveFailed())
            compare(Plan.plannedSteps(athlete, page.stepsOf, page.ownFrom, 1)[0].text, "80/3/2")
        }

        // As do the forms for MAZ and competitions
        function test_otherForms() {
            const w = createTemporaryObject(mainComponent, null)
            w.athlete = athlete
            const tabs = findChild(w, "mainTabs"), ask = findChild(w, "discardConfirm")
            tabs.currentIndex = w.planningTab
            const maz = w.planningPage.mazPane
            maz.select("")
            for (const [name, text] of [["mazName", "Sperre"], ["mazFrom", "10/2031"], ["mazTo", "20/2031"]])
                findChild(maz, name).text = text
            maz.dirty = true
            testDatabase.setReadOnly(true)
            w.close()
            tryCompare(ask, "opened", true)
            compare(tabs.currentIndex, w.planningTab)
            ask.reject()
            tryCompare(ask, "visible", false)
            maz.select("")

            tabs.currentIndex = w.competitionsTab
            w.competitionsPage.edit(null)
            w.competitionsPage.dirty = true
            w.close()
            tryCompare(ask, "opened", true)
            compare(tabs.currentIndex, w.competitionsTab)
            ask.reject()
            tryCompare(ask, "visible", false)
            w.competitionsPage.edit(null)
        }
    }
}

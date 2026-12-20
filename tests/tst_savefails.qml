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
    }
}

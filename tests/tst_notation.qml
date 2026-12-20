import QtQuick
import QtQuick.Controls
import QtTest
import Trainingsplaner

// A line of weight steps typed as notation, "70/3/2 80/2/2", into the
// session panel: "/" in a weight opens one field for the whole line
Item {
    id: window
    width: 1200
    height: 600

    Component {
        id: stepsComponent
        StepsEditor { width: 800; jump: 5 }
    }

    Component { id: sessionComponent; SessionEditor { width: 800; height: 600 } }
    Component { id: exerciseComponent; ExerciseEditor { width: 800; height: 600 } }

    TestCase {
        name: "Notation"
        when: windowShown

        function type(text) {
            for (const ch of text)
                keyClick(ch)
        }

        function startIn(e) {
            waitForRendering(window)
            mouseClick(findChild(e, "kg0"))
        }

        function test_lineTypedAsNotation() {
            const e = createTemporaryObject(stepsComponent, window)
            startIn(e)
            type("70")
            verify(!e.notationMode)
            keyClick("/")
            verify(e.notationMode)
            const field = findChild(e, "notationField")
            compare(field.text, "70/")
            verify(field.activeFocus)
            type("3/2 80/2/2 85")
            keyClick(Qt.Key_Return)
            verify(!e.notationMode)
            compare(e.value(), [{ kg: 70, reps: 3, sets: 2, failed: 0 },
                                { kg: 80, reps: 2, sets: 2, failed: 0 },
                                { kg: 85, reps: 1, sets: 1, failed: 0 }])
            // The focus waits in the empty step after the line
            tryVerify(() => findChild(e, "kg3") !== null && findChild(e, "kg3").activeFocus)
        }

        function test_unreadableLineStays() {
            const e = createTemporaryObject(stepsComponent, window)
            startIn(e)
            keyClick("/")
            const field = findChild(e, "notationField")
            type("70/3/2 achtzig")
            verify(!e.notationValid)
            verify(field.error)
            keyClick(Qt.Key_Return)
            // Not taken: still shown, nothing changed
            verify(e.notationMode)
            compare(e.value().length, 0)
            // Esc goes back without a change
            keyClick(Qt.Key_Escape)
            verify(!e.notationMode)
            compare(e.value().length, 0)
        }

        function test_existingLineEdited() {
            const e = createTemporaryObject(stepsComponent, window, {
                initialSteps: [{ kg: 60, reps: 3, sets: 1 }, { kg: 65, reps: 2, sets: 2 }] })
            waitForRendering(window)
            // From the empty step after the line: the line so far
            mouseClick(findChild(e, "kg2"))
            type("72")
            keyClick("/")
            compare(findChild(e, "notationField").text, "60/3/1 65/2/2 72/")
            type("2/1")
            keyClick(Qt.Key_Tab)
            verify(!e.notationMode)
            compare(e.value().map(s => s.kg), [60, 65, 72])
        }

        function test_halfKilos() {
            const e = createTemporaryObject(stepsComponent, window)
            startIn(e)
            type("62,5")
            compare(e.steps[0].kg, 62.5)
            keyClick("/")
            compare(findChild(e, "notationField").text, "62,5/")
            type("3/2 70,5/2/2")
            keyClick(Qt.Key_Return)
            compare(e.value().map(s => s.kg), [62.5, 70.5])
            compare(findChild(e, "kg0").text, "62,5")
            compare(e.notation(), "62,5/3/2 70,5/2/2")
            // A comma between steps still separates them
            compare(e.parseNotation("70/3/2,82,5/1/2,90").map(s => s.kg), [70, 82.5, 90])
            // Two digits after it can be either: refused
            compare(e.parseNotation("62,50/3/2"), null)
            compare(e.parseNotation("70/3/2 82,25/3/2"), null)
            // ↑ and ↓ stay on the 2.5 kg grid
            const field = findChild(e, "kg0")
            field.forceActiveFocus()
            keyClick(Qt.Key_Up)
            compare(field.text, "65")
            keyClick(Qt.Key_Down)
            compare(field.text, "62,5")
        }

        function test_failedAttemptsInTheIst() {
            const e = createTemporaryObject(stepsComponent, window, { actual: true })
            startIn(e)
            keyClick("/")
            type("90/1/3/1")
            keyClick(Qt.Key_Return)
            compare(e.value(), [{ kg: 90, reps: 1, sets: 3, failed: 1 }])
            // In the Plan a fourth number is no step
            compare(e.parseNotation("90/1/3"), [{ kg: 90, reps: 1, sets: 3, failed: 0 }])
            e.actual = false
            compare(e.parseNotation("90/1/3/1"), null)
            // A step still being typed reads as far as it goes
            compare(e.parseNotation("70/3/2 74/1/"), [{ kg: 70, reps: 3, sets: 2, failed: 0 },
                                                      { kg: 74, reps: 1, sets: 1, failed: 0 }])
            compare(e.parseNotation("70//2"), null)
        }

        // Saving in the middle of the line takes it; one that cannot be
        // read stays, and the panel with it
        function test_savedWhileTyping() {
            const monday = "2031-05-05"
            for (const name of ["SessionEditor", "ExerciseEditor"]) {
                const session = name === "SessionEditor"
                Store.saveSession("test_tina", monday, "P", { day: 1, number: 1, note: "", entries: [
                    { kind: 0, exercise: 1, steps: [{ kg: 50, reps: 3, sets: 2 }] } ] })
                const e = createTemporaryObject(session ? sessionComponent : exerciseComponent, window)
                verify(session ? e.edit("test_tina", monday, "P", 1, 1) : e.edit("test_tina", monday, "P", 1))
                waitForRendering(window)
                const kg = findChild(e, "kg1")
                mouseClick(kg)
                type("70/3/2 80/")
                const field = findChild(e, "notationField")
                verify(field.activeFocus)
                type("x")
                verify(!e.save(), name)
                verify(e.dirty)
                verify(!e.saveFailed)
                verify(e.error.indexOf("70/3/2 80/x") > 0, e.error)
                verify(!e.close())
                keyClick(Qt.Key_Backspace)
                type("2/2")
                verify(e.save(), name)
                compare(e.error, "")
                compare(Store.session("test_tina", monday, "P", 1, 1).entries[0].steps.map(s => [s.kg, s.reps, s.sets]),
                        [[50, 3, 2], [70, 3, 2], [80, 2, 2]], name)
                Store.removeSession("test_tina", monday, "P", 1, 1)
            }
        }

        // Another session chosen with an unreadable line: the panel stays
        // and names it, instead of dropping it
        function test_unreadableLineKeepsPanel() {
            const monday = "2031-05-12"
            for (const day of [1, 2])
                Store.saveSession("test_tina", monday, "P", { day: day, number: 1, note: "", entries: [
                    { kind: 0, exercise: day, steps: [{ kg: 50, reps: 3, sets: 2 }] } ] })
            for (const name of ["SessionEditor", "ExerciseEditor"]) {
                const session = name === "SessionEditor"
                const e = createTemporaryObject(session ? sessionComponent : exerciseComponent, window)
                const show = n => session ? e.edit("test_tina", monday, "P", n, 1) : e.edit("test_tina", monday, "P", n)
                verify(show(1))
                waitForRendering(window)
                mouseClick(findChild(e, "kg1"))
                type("/60/3x")
                verify(e.dirty, name)
                verify(!show(2), name)
                verify(e.error.indexOf("60/3x") > 0, e.error)
                compare(session ? e.day : e.exercise, 1)
                keyClick(Qt.Key_Escape)
                verify(show(2), name)
                e.close()
            }
            for (const day of [1, 2])
                Store.removeSession("test_tina", monday, "P", day, 1)
        }

        // "/" in the last weight that has its reps and sets keeps them
        function test_lastStepKeepsItsCounts() {
            const e = createTemporaryObject(stepsComponent, window, {
                initialSteps: [{ kg: 70, reps: 3, sets: 2 }, { kg: 80, reps: 2, sets: 4 }] })
            waitForRendering(window)
            mouseClick(findChild(e, "kg1"))
            keyClick("/")
            compare(findChild(e, "notationField").text, "70/3/2 80/2/4")
            keyClick(Qt.Key_Return)
            compare(e.value().map(s => [s.kg, s.reps, s.sets]), [[70, 3, 2], [80, 2, 4]])
        }

        // Half a step or a line without its exercise is not left out in
        // silence: the panel stays and says what is missing
        function test_unfinishedLines() {
            const monday = "2031-05-19"
            const stored = () => Store.session("test_tina", monday, "P", 1, 1).entries
            const e = createTemporaryObject(sessionComponent, window)
            verify(e.edit("test_tina", monday, "P", 1, 1))
            e.addEntry({ kind: 0, steps: [] }, false)
            waitForRendering(window)
            mouseClick(findChild(e, "kg0"))
            type("80")
            verify(!e.save())
            verify(e.error.indexOf("80 kg fehlen die Wiederholungen") >= 0, e.error)
            waitForRendering(window) // the message moves the lines
            mouseClick(findChild(e, "reps0"))
            type("3")
            verify(!e.save())
            verify(e.error.indexOf("Nummer der Übung") > 0, e.error)
            waitForRendering(window)
            mouseClick(findChild(e, "exerciseField"))
            type("1")
            // The proposed next weight is no step and needs nothing
            verify(e.save(), e.error)
            compare(stored().length, 1)
            compare(stored()[0].steps.map(s => [s.kg, s.reps, s.sets]), [[80, 3, 1]])
            e.close()
            Store.removeSession("test_tina", monday, "P", 1, 1)

            // A step whose weight was cleared keeps its reps and gets no
            // proposal, which would not count
            const line = createTemporaryObject(stepsComponent, window, {
                initialSteps: [{ kg: 70, reps: 3, sets: 2 }, { kg: 80, reps: 2, sets: 4 }] })
            waitForRendering(window)
            const second = findChild(line, "kg1")
            mouseClick(second); second.selectAll(); keyClick(Qt.Key_Delete)
            const first = findChild(line, "kg0")
            mouseClick(first); first.selectAll(); type("75")
            compare(second.text, "")
            compare(line.problem(), "Bei einer Laststufe fehlt das Gewicht.")
        }
    }
}

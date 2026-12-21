import QtQuick
import QtTest
import Trainingsplaner

// Projects: one database file each. A new one starts empty, another one
// opens in place of the open one, "Speichern unter" works on in a copy,
// and the program comes back to the one it started with.
Item {
    width: 1366
    height: 900

    Component {
        id: mainComponent
        Main {}
    }

    TestCase {
        name: "Projects"
        when: windowShown

        property string original
        property string folder

        function initTestCase() {
            original = Store.databasePath
            folder = original.replace(/[\\/][^\\/]*$/, "")
        }

        function cleanup() {
            compare(Store.openProject(original), "")
        }

        function test_newProjectStartsEmpty() {
            verify(Store.athletes.some(a => a.id === "test_tina"))
            const monday = Store.mondayOf(Store.today())
            Store.copyWeek("test_tina", monday, "plan")
            verify(Store.clipboardLabel !== "")

            compare(Store.newProject(folder + "/leer"), "")
            compare(Store.projectName, "leer")
            verify(Store.databasePath.endsWith("leer.trainingsplaner"))
            compare(Store.athletes.length, 0)
            // The copied week was the other file's
            compare(Store.clipboardLabel, "")
            // The one before is offered to go back to
            verify(Store.recentProjects.some(p => p.name === "qml"))

            const id = Store.saveAthlete({ lastName: "Neu", firstName: "Nina", sex: 1 })
            compare(Store.openProject(original), "")
            verify(Store.athletes.some(a => a.id === "test_tina"))
            verify(!Store.athletes.some(a => a.id === id))
            verify(Store.recentProjects.some(p => p.name === "leer"))

            // The new one is kept
            compare(Store.openProject(folder + "/leer.trainingsplaner"), "")
            compare(Store.athletes.map(a => a.id), [id])
        }

        // A new project never replaces a file
        function test_newProjectNeedsNewName() {
            compare(Store.newProject(folder + "/zweimal"), "")
            compare(Store.openProject(original), "")
            verify(Store.newProject(folder + "/zweimal.trainingsplaner").indexOf("gibt es schon") > 0)
            verify(Store.athletes.some(a => a.id === "test_tina"))
        }

        // What cannot be opened leaves the open project open
        function test_openRefused() {
            verify(Store.openProject(folder + "/fehlt.trainingsplaner").indexOf("gibt es nicht") > 0)
            verify(Store.openProject(folder).indexOf("lässt sich nicht öffnen") >= 0)
            compare(Store.databasePath, original)
            verify(Store.athletes.some(a => a.id === "test_tina"))
        }

        function test_saveAs() {
            const before = Store.athletes.length
            // As the file dialog gives it: file:///C:/… on Windows
            const url = "file://" + (folder.startsWith("/") ? "" : "/") + folder + "/kopie"
            compare(Store.saveProjectAs(url), "")
            compare(Store.projectName, "kopie")
            compare(Store.athletes.length, before)
            // Changes go into the copy only
            const id = Store.saveAthlete({ lastName: "Kopie", firstName: "Karl", sex: 0 })
            compare(Store.openProject(original), "")
            verify(!Store.athletes.some(a => a.id === id))
        }

        // A copy that fails leaves the file it was to replace as it was
        function test_saveAsKeepsOldFile() {
            compare(Store.newProject(folder + "/ziel"), "")
            const id = Store.saveAthlete({ lastName: "Bleibt", firstName: "Berta", sex: 1 })
            compare(Store.openProject(original), "")
            testDatabase.setReadOnly(true)
            const error = Store.saveProjectAs(folder + "/ziel")
            testDatabase.setReadOnly(false)
            verify(error.indexOf("lässt sich nicht anlegen") > 0, error)
            compare(Store.databasePath, original)
            compare(Store.openProject(folder + "/ziel.trainingsplaner"), "")
            compare(Store.athletes.map(a => a.id), [id])

            // One that succeeds replaces it
            compare(Store.openProject(original), "")
            compare(Store.saveProjectAs(folder + "/ziel"), "")
            verify(Store.athletes.some(a => a.id === "test_tina"))
            verify(!Store.athletes.some(a => a.id === id))
        }

        // The last project on a stick that is not plugged in: the usual one
        // opens, the window says so, and the last one is not forgotten
        function test_missingAtStart() {
            // With "/" on Windows too, as the settings keep the paths
            const dir = folder.replace(/\\/g, "/")
            const open = () => Store.databasePath.replace(/\\/g, "/")
            const stick = dir + "/stick.trainingsplaner", away = dir + "/weg", usual = dir + "/ueblich.sqlite"
            compare(Store.newProject(stick), "")
            const id = Store.saveAthlete({ lastName: "Stick", firstName: "Stina", sex: 1 })
            compare(Store.openProject(original), "")
            // There: it opens, without a word
            let s = testDatabase.start(stick, usual)
            verify(s.ok)
            compare([s.path, s.missing, s.last], [stick, "", stick])
            // Not a database: the same as missing
            s = testDatabase.start(dir, usual)
            compare([s.ok, s.path, s.missing, s.last], [true, usual, dir, dir])
            // None yet: the usual one is the last from then on
            s = testDatabase.start("", usual)
            compare([s.ok, s.path, s.missing, s.last], [true, usual, "", usual])

            // The usual one was the last and its file is gone: it is made
            // anew, as at the first start, and nothing is missing
            const fresh = dir + "/neu.sqlite"
            s = testDatabase.start(fresh, fresh)
            compare([s.ok, s.path, s.missing, s.last], [true, fresh, "", fresh])

            verify(testDatabase.rename(stick, away))
            s = testDatabase.start(stick, usual)
            compare([s.ok, s.path, s.missing, s.last], [true, usual, stick, stick])
            verify(s.reason !== "")

            const w = createTemporaryObject(mainComponent, null, { missingProject: s.missing, missingReason: s.reason })
            const dialog = findChild(w, "missingProjectDialog")
            tryCompare(dialog, "opened", true)
            verify(!findChild(w, "welcomeDialog").visible)
            // Still not there: it asks again
            dialog.accept()
            tryCompare(dialog, "visible", false)
            tryCompare(dialog, "opened", true)
            compare(open(), usual)
            // Plugged in
            verify(testDatabase.rename(away, stick))
            dialog.accept()
            tryCompare(dialog, "visible", false)
            compare(open(), stick)
            compare(w.athlete, id)

            // Or the user goes on in the usual one
            testDatabase.start(dir + "/nie.trainingsplaner", usual)
            compare(testDatabase.lastProject(), dir + "/nie.trainingsplaner")
            dialog.open()
            tryCompare(dialog, "opened", true)
            // Only by its button, not by Esc
            keyClick(Qt.Key_Escape)
            wait(50)
            verify(dialog.opened)
            compare(testDatabase.lastProject(), dir + "/nie.trainingsplaner")
            dialog.reject()
            compare(testDatabase.lastProject(), usual)
        }

        // The window follows: its title names the project, the pages show
        // the other file's athletes, a new project brings the welcome dialog
        function test_windowFollows() {
            const w = createTemporaryObject(mainComponent, null)
            verify(w.title.indexOf("qml – ") === 0)
            verify(w.athlete !== "")
            verify(w.switchProject(() => Store.newProject(folder + "/fenster")))
            compare(w.title.indexOf("fenster – "), 0)
            compare(w.athlete, "")
            compare(findChild(w, "weekPage").athleteId, "")
            const id = Store.saveAthlete({ lastName: "Fenster", firstName: "Fritz", sex: 0 })
            compare(w.athlete, id)
            verify(w.switchProject(() => Store.openProject(original)))
            verify(w.athlete !== id && w.athlete !== "")
            compare(findChild(w, "weekPage").athleteId, w.athlete)

            // An error is shown, and the project stays
            verify(!w.switchProject(() => Store.openProject(folder + "/fehlt.trainingsplaner")))
            const error = findChild(w, "projectError")
            tryCompare(error, "opened", true)
            error.close()
            compare(Store.databasePath, original)
        }

        // The forms show the other project's data, also for an athlete and
        // a competition both have: the next save must not bring the old
        // project's over
        function test_formsFollow() {
            const w = createTemporaryObject(mainComponent, null)
            const id = Store.saveAthlete({ lastName: "Beide", firstName: "Bea", sex: 1, phone: "alt" })
            const day = { athleteId: id, date: "2031-03-07", name: "Pokal alt", type: 0 }
            compare(Store.saveCompetition(day, "", ""), "")
            const maz = Plan.saveMaz({ name: "Altes MAZ", shortName: "AM", sex: 1, from: "10/2031", to: "20/2031" }).id
            w.athlete = id
            const tabs = findChild(w, "mainTabs")
            for (const tab of [w.competitionsTab, w.planningTab, w.athletesTab])
                tabs.currentIndex = tab
            const athletes = w.athletesPage, competitions = w.competitionsPage
            const mazPane = findChild(w.planningPage, "mazPane")
            athletes.select(id)
            mazPane.select(maz)
            competitions.edit(competitions.list[0])

            // A copy with other values under the same keys
            verify(w.switchProject(() => Store.saveProjectAs(folder + "/formen")))
            Store.saveAthlete({ id: id, lastName: "Beide", firstName: "Bea", sex: 1, phone: "neu" })
            Store.saveCompetition(Object.assign({}, day, { name: "Pokal neu" }), "2031-03-07", "")
            Plan.saveMaz({ id: maz, name: "Neues MAZ", shortName: "NM", sex: 1, from: "10/2031", to: "20/2031" })
            verify(w.switchProject(() => Store.openProject(original)))
            compare(findChild(athletes, "phoneField").text, "alt")
            verify(w.switchProject(() => Store.openProject(folder + "/formen.trainingsplaner")))
            compare(findChild(athletes, "phoneField").text, "neu")
            compare(competitions.current.name, "Pokal neu")
            compare(findChild(mazPane, "mazName").text, "Neues MAZ")

            // One without them: nothing of the old project is left to save
            verify(w.switchProject(() => Store.newProject(folder + "/formenleer")))
            compare(athletes.selectedId, "")
            compare(competitions.current, null)
            compare(mazPane.mazId, "")
            verify(w.saveAll())
            compare(Store.athletes.length, 0)
            compare(Plan.mazList.length, 0)

            verify(w.switchProject(() => Store.openProject(original)))
            Plan.removeMaz(maz)
            Store.removeAthlete(id)
        }

        // A number still being typed in the ITP or the Laststufen belongs to
        // the project it was typed in
        function test_typedPlanStays() {
            const w = createTemporaryObject(mainComponent, null)
            const id = Store.saveAthlete({ lastName: "Tippt", firstName: "Toni", sex: 0 })
            w.athlete = id
            findChild(w, "mainTabs").currentIndex = w.planningTab
            const page = w.planningPage
            page.showTab("itp")
            const table = findChild(page, "itpTable"), week = page.fromMonday
            const at = (r, c) => { const i = table.itemAtCell(Qt.point(c, r)); return i ? i.editor : null }
            tryVerify(() => table.rows > 0)
            waitForRendering(table)
            table.focusCell(0, 0)
            tryVerify(() => at(0, 0) !== null)
            at(0, 0).text = "77"
            verify(w.switchProject(() => Store.saveProjectAs(folder + "/tippt")))
            compare(Plan.itpForWeek(id, week, 1).wh, 77)
            verify(w.switchProject(() => Store.openProject(original)))
            compare(Plan.itpForWeek(id, week, 1).wh, 77)

            page.showTab("laststufen")
            const list = findChild(page, "stepsList")
            tryVerify(() => findChild(list, "steps0") !== null)
            const field = findChild(list, "steps0")
            field.text = "80/x"
            verify(!w.saveAll())
            compare(field.text, "80/x")
            field.text = "80/3/2"
            verify(w.saveAll())
            compare(Plan.plannedSteps(id, 1, week, 1)[0].text, "80/3/2")
            Store.removeAthlete(id)
        }

        // "Änderungen seit" starts at the last export that missed nothing,
        // each project's own
        function test_lastExport() {
            const file = n => "file://" + (folder.startsWith("/") ? "" : "/") + folder + "/" + n + ".bak"
            compare(Store.newProject(folder + "/export"), "")
            compare(Store.lastExport(), "")
            const id = Store.saveAthlete({ lastName: "Export", firstName: "Eva", sex: 1 })
            // One athlete's weeks are not all
            Store.exportBak(file("eine"), "athlete", "", "", id, "10/2031", "12/2031")
            compare(Store.lastExport(), "")
            // Without one of all data, changes since a day leave a gap
            Store.exportBak(file("heute"), "since", "01.01.2026", "", "", "", "")
            compare(Store.lastExport(), "")
            Store.exportBak(file("alle"), "all", "", "", "", "", "")
            const last = Store.lastExport()
            verify(last !== "")
            // Changes from later on leave a gap; from before they do not
            const year = new Date().getFullYear()
            Store.exportBak(file("luecke"), "since", "01.01." + (year + 1), "", "", "", "")
            compare(Store.lastExport(), last)
            Store.exportBak(file("seit"), "since", "01.01." + (year - 1), "", "", "", "")
            verify(Store.lastExport() !== "")

            // What an import brings is older than its arrival: the next
            // export starts before it, so it passes it on
            const old = file("alt")
            testDatabase.write(old, 'INSERT IGNORE INTO sp VALUES ("alt_a","N","2020-05-04 10:00:00",NOW(),"u",'
                                    + '"Alt","Anton","0",NULL,"",NULL)\r\n')
            Store.importBak(old, false)
            compare(Store.lastExport(), "04.05.2020 10:00")
            verify(Store.exportBak(file("weiter"), "since", "04.05.2020", "10:00", "", "", "").indexOf("Sportler: 2") >= 0)
            verify(Store.lastExport() !== "04.05.2020 10:00")

            // A copy goes on from there
            compare(Store.saveProjectAs(folder + "/exportkopie"), "")
            verify(Store.lastExport() !== "")

            compare(Store.openProject(original), "")
            compare(Store.lastExport(), "")
        }
    }
}

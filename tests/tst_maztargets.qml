import QtQuick
import QtTest
import Trainingsplaner

// The athletes' targets in a MAZ: leaving a field saves only a change, and
// the hidden ITP grid catches up when it shows again instead of on every
// save (which made tabbing through the targets wait for it)
Item {
    Component { id: main; Main {} }

    SignalSpy { id: planChanged; target: Plan; signalName: "changed" }

    TestCase {
        name: "MazTargets"
        when: windowShown

        function fieldWithText(item, text) {
            if (!item)
                return null
            if (item.text === text && item.validator !== undefined && item.visible)
                return item
            for (const c of item.children) {
                const r = fieldWithText(c, text)
                if (r)
                    return r
            }
            return null
        }

        function test_tabSavesOnlyChanges() {
            const w = createTemporaryObject(main, null)
            const id = Store.createDemoData()
            const today = Store.mondayOf(Store.today())
            const maz = Plan.saveMaz({ name: "Probe", shortName: "PR", sex: 1, from: Store.weekLabel(today),
                                       to: Store.weekLabel(Store.addWeeks(today, 15)), buildUp: Store.weekLabel(today),
                                       peakPhase: Store.weekLabel(Store.addWeeks(today, 10)) }).id
            Plan.saveMazAthlete({ mazId: maz, athleteId: id, weightClass: 64, targetSnatch: 75, targetCleanJerk: 98 })
            w.athlete = id
            findChild(w, "mainTabs").currentIndex = w.planningTab
            const plan = findChild(w, "planningPage")
            plan.showTab("itp")
            plan.chooseMaz(maz)
            plan.showTab("maz")
            findChild(plan, "mazPane").select(maz)
            let field = null
            tryVerify(() => (field = fieldWithText(plan, "64")) !== null)

            // Tabbing through: nothing changed, nothing saved
            planChanged.clear()
            field.forceActiveFocus()
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Tab)
            compare(planChanged.count, 0)

            // A change is saved once; the hidden grid only notes it
            field.forceActiveFocus()
            field.text = "67"
            keyClick(Qt.Key_Tab)
            compare(planChanged.count, 1)
            compare(Plan.mazAthletes(maz).find(a => a.athleteId === id).weightClass, 67)
            keyClick(Qt.Key_Tab)
            compare(planChanged.count, 1)
            verify(plan.itpStale)
            plan.showTab("itp")
            tryVerify(() => !plan.itpStale)

            // Half kilos in a target
            plan.showTab("maz")
            const target = findChild(plan, "targetSnatch")
            tryVerify(() => target.visible)
            target.forceActiveFocus()
            target.text = "77,5"
            keyClick(Qt.Key_Tab)
            compare(Plan.mazAthletes(maz)[0].targetSnatch, 77.5)

            // Without "Auswahl" the athlete is not in the group analysis
            const name = Plan.mazAthletes(maz)[0].displayName
            const listed = () => JSON.stringify(Analysis.group({ mazId: maz, mode: 0 })).indexOf(name) >= 0
            verify(listed())
            const box = findChild(plan, "selected")
            verify(box.checked)
            mouseClick(box)
            verify(!box.checked)
            compare(Plan.mazAthletes(maz)[0].selected, false)
            compare(Plan.mazAthletes(maz)[0].targetSnatch, 77.5)
            verify(!listed())

            Plan.removeMaz(maz)
            Store.removeDemoData()
        }

        // A target just typed is kept when another MAZ is clicked, which
        // leaves the focus in the field
        function test_targetKeptOnSwitch() {
            const a = Store.saveAthlete({ lastName: "Ziel", firstName: "Zita", sex: 1 })
            const maz = n => Plan.saveMaz({ name: n, shortName: n, sex: 1, from: "10/2031", to: "20/2031" }).id
            const one = maz("Eins"), two = maz("Zwei")
            Plan.saveMazAthlete({ mazId: one, athleteId: a, targetSnatch: 70 })
            const w = createTemporaryObject(main, null)
            findChild(w, "mainTabs").currentIndex = w.planningTab
            const plan = findChild(w, "planningPage")
            plan.showTab("maz")
            const pane = findChild(plan, "mazPane")
            pane.select(one)
            // The rows from before are gone first
            waitForRendering(pane)
            let field = null
            tryVerify(() => (field = findChild(pane, "targetSnatch")) !== null)
            const row = (item) => {
                if (item.modelData && item.modelData.id === two && item.deleteRequested !== undefined)
                    return item
                for (const c of item.children) {
                    const r = row(c)
                    if (r)
                        return r
                }
                return null
            }
            mouseClick(field)
            tryCompare(field, "activeFocus", true)
            field.clear()
            keyClick("7")
            keyClick("7")
            compare(field.text, "77")
            mouseClick(row(pane))
            tryCompare(pane, "mazId", two)
            compare(Plan.mazAthletes(one)[0].targetSnatch, 77)
            Plan.removeMaz(one)
            Plan.removeMaz(two)
            Store.removeAthlete(a)
        }
    }
}

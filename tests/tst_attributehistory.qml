import QtQuick
import QtTest
import QtQuick.Controls
import Trainingsplaner

// Erfassung Kader: all rows are edited together and saved with one
// button; a wrong row stops the save; reopened for another attribute the
// dialog fits its own rows, not the last opening's
Item {
    id: window
    width: 1200
    height: 800

    Component { id: pageComponent; AthletesPage { anchors.fill: parent } }

    AttributeHistoryDialog {
        id: dialog
    }

    TestCase {
        name: "AttributeHistory"
        when: windowShown

        // The rows the list shows, top to bottom; a removed row lingers
        // with index -1 until it is destroyed
        function rowsOf(item, out) {
            for (const c of item.children) {
                if (c.objectName === "historyRow" && c.index >= 0)
                    out.push(c)
                rowsOf(c, out)
            }
            return out.sort((a, b) => a.index - b.index)
        }

        function setText(field, text) {
            field.text = text
            field.textEdited()
        }

        function test_editSaveAndHeight() {
            compare(Store.saveAttributeHistory("test_tina", "Kader", [
                { from: "01.01.2030", to: "31.05.2030", text: "NK2" },
                { from: "01.06.2030", to: "", text: "NK1" },
                { from: "01.09.2030", to: "", text: "OK" },
            ]), "")
            dialog.edit("test_tina", "Kader")
            tryCompare(dialog, "opened", true)
            tryVerify(() => rowsOf(dialog.contentItem, []).length === 3)
            compare(rowsOf(dialog.contentItem, []).map(r => findChild(r, "valueBox").editText).join(" "), "NK2 NK1 OK")
            verify(!dialog.dirty)
            waitForRendering(dialog.contentItem)
            const tall = dialog.height

            // Remove the last row, add one, fill it in
            mouseClick(findChild(rowsOf(dialog.contentItem, [])[2], "removeButton"))
            mouseClick(findChild(dialog.footer, "addButton"))
            tryVerify(() => rowsOf(dialog.contentItem, []).length === 3)
            const row = rowsOf(dialog.contentItem, [])[2]
            setText(findChild(row, "fromField"), "1.1.2031")
            findChild(row, "valueBox").editText = "PK"
            verify(dialog.dirty)

            // "bis" before "von": nothing is saved, the dialog stays open
            setText(findChild(rowsOf(dialog.contentItem, [])[0], "toField"), "01.01.2029")
            mouseClick(findChild(dialog.footer, "saveButton"))
            verify(dialog.error.startsWith("Zeile 1:"), dialog.error)
            verify(dialog.visible)
            compare(Store.attributeHistory("test_tina", "Kader").length, 3)

            setText(findChild(rowsOf(dialog.contentItem, [])[0], "toField"), "31.05.2030")
            mouseClick(findChild(dialog.footer, "saveButton"))
            compare(dialog.error, "")
            tryCompare(dialog, "visible", false)
            const saved = Store.attributeHistory("test_tina", "Kader")
            compare(saved.map(r => r.from + " " + r.text).join(", "),
                    "01.01.2030 NK2, 01.06.2030 NK1, 01.01.2031 PK")

            // Another attribute without records: one empty row, a lower dialog
            dialog.edit("test_tina", "Bundeswehr")
            tryCompare(dialog, "opened", true)
            tryVerify(() => rowsOf(dialog.contentItem, []).length === 1)
            tryVerify(() => dialog.height < tall - 40)
            // Changed, Abbrechen asks first
            setText(findChild(rowsOf(dialog.contentItem, [])[0], "fromField"), "01.02.2031")
            mouseClick(findChild(dialog.footer, "cancelButton"))
            verify(dialog.visible)
            keyClick(Qt.Key_Escape)   // keep editing
            tryCompare(DialogStack, "open", 1)
            verify(dialog.visible)
            mouseClick(findChild(dialog.footer, "cancelButton"))
            tryCompare(DialogStack, "open", 2)
            const confirm = findChild(dialog, "discardConfirm")
            tryCompare(confirm, "opened", true)
            mouseClick(confirm.standardButton(Dialog.Discard))
            tryCompare(dialog, "visible", false)
            compare(Store.attributeHistory("test_tina", "Bundeswehr").length, 0)

            compare(Store.saveAttributeHistory("test_tina", "Kader", []), "")
        }

        // Many rows: the dialog stops at the window's height and scrolls,
        // the buttons stay below the rows; fewer rows: it shrinks again
        function test_scrollsAndShrinks() {
            dialog.edit("test_tina", "BSP")
            tryCompare(dialog, "opened", true)
            for (let i = 0; i < 24; ++i)
                dialog.addRow()
            tryVerify(() => dialog.height === dialog.parent.height - 40)
            const list = findChild(dialog.contentItem, "rowList")
            const bar = list.ScrollBar.vertical
            tryVerify(() => bar.visible && bar.size < 1)
            // The add button stays in view below the scrolled rows, and the
            // rows are scrolled to the newest
            verify(findChild(dialog.footer, "addButton").visible)
            tryVerify(() => list.atYEnd)
            const full = dialog.height
            for (let i = 0; i < 22; ++i) {
                const n = list.count
                tryVerify(() => rowsOf(dialog.contentItem, []).length > 0)
                findChild(rowsOf(dialog.contentItem, [])[0], "removeButton").clicked()
                tryCompare(list, "count", n - 1)
            }
            tryVerify(() => dialog.height < full - 300)
            verify(bar.size >= 1 || !bar.visible)
            dialog.dirty = false
            dialog.close()
            tryCompare(dialog, "visible", false)
        }

        // One row or several at a time: the newest is in view to its lower
        // edge, however late the list gets its height
        function test_newestInView() {
            for (const atOnce of [1, 24]) {
                dialog.edit("test_tina", "BSP")
                tryCompare(dialog, "opened", true)
                const list = findChild(dialog.contentItem, "rowList")
                for (let i = 0; i < 24; ++i) {
                    dialog.addRow()
                    if ((i + 1) % atOnce === 0) {
                        wait(20)
                        tryVerify(() => list.atYEnd, 1000, atOnce + " at once, row " + i)
                    }
                }
                dialog.dirty = false
                dialog.close()
                tryCompare(dialog, "visible", false)
            }
        }

        // Opened from the athlete's form: saving the history shows the new
        // value there and leaves what was typed in the other fields
        function test_formKeepsItsEdits() {
            const id = Store.saveAthlete({ lastName: "Verlauf", firstName: "Vera", sex: 1, phone: "1" })
            const page = createTemporaryObject(pageComponent, window)
            page.select(id)
            const phone = findChild(page, "phoneField")
            phone.text = "22"
            page.dirty = true
            const history = findChild(page, "historyDialog")
            history.edit(id, "Kader")
            tryCompare(history, "opened", true)
            compare(Store.saveAttributeHistory(id, "Kader", [{ from: "01.01.2020", to: "", text: "NK1" }]), "")
            history.changed()
            compare(phone.text, "22")
            verify(page.dirty)
            compare(findChild(page, "attr_Kader").editText, "NK1")
            page.save()
            const a = Store.athletes.find(x => x.id === id)
            compare(a.phone, "22")
            compare(a.attributes.Kader, "NK1")
            history.dirty = false
            history.close()
            tryCompare(history, "visible", false)
            page.select("")
            Store.removeAthlete(id)
        }
    }
}

import QtQuick
import QtTest
import QtQuick.Controls
import Trainingsplaner

// The analysis' toolbar fits into the smallest window (Main.qml: 1000 px):
// its right buttons show their icons only there
Item {
    id: w
    width: 1366
    height: 700

    AnalysisPage { id: page; anchors.fill: parent; choosesAthlete: false }

    TestCase {
        name: "AnalysisBar"
        when: windowShown

        function test_barFits() {
            const save = findChild(page, "saveAsButton")
            compare(save.text, "Speichern unter")
            for (const width of [1366, 1120, 1119, 1000]) {
                w.width = width
                tryCompare(page, "width", width)
                tryVerify(() => save.mapToItem(page, save.width, 0).x <= width - 8, 2000, String(width))
            }
            compare(save.text, "")
            verify(save.toolTip.startsWith("Speichern unter"))
        }
    }
}

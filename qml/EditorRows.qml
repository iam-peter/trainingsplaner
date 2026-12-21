import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The rows of a dialog that edits them in place: as high as they are,
// until the dialog reaches the window's height; then the list scrolls.
ListView {
    id: list

    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumHeight: Math.min(contentHeight, 80)
    Layout.preferredHeight: contentHeight + topMargin + bottomMargin
    clip: true
    // The fields' borders sit on the edge: without a pixel around, the
    // clip cut the first row's top line
    topMargin: 1
    bottomMargin: 1
    boundsBehavior: Flickable.StopAtBounds
    spacing: 8

    // Brings a new last row into view. The list may get its height, and
    // with it its end, only after it has the row: it follows until the
    // user scrolls or removes one.
    function showNewest() {
        toEnd = true
        Qt.callLater(scrollToEnd)
    }
    property bool toEnd: false
    property int rowsBefore: 0
    function scrollToEnd() {
        if (!toEnd)
            return
        forceLayout()
        positionViewAtEnd()
        // That leaves out the margin, and with it the row's lower edge
        if (contentHeight + topMargin + bottomMargin > height)
            contentY = originY + contentHeight + bottomMargin - height
    }
    onHeightChanged: Qt.callLater(scrollToEnd)
    onMovementStarted: toEnd = false
    onCountChanged: {
        if (count < rowsBefore)
            toEnd = false
        rowsBefore = count
    }
}

import QtQuick 2.12
import QtQuick.Controls 1.2
import QtQuick.Controls 2.12 as Controls2
import QtQuick.Layouts 1.12

Controls2.Dialog {
    id: root

    property string text
    property string informativeText
    property string acceptText: qsTr("OK")
    property string rejectText: qsTr("Cancel")
    property bool showCancel: true

    parent: Controls2.Overlay.overlay
    modal: true
    closePolicy: Controls2.Popup.NoAutoClose
    width: 460
    padding: 16

    SystemPalette {
        id: palette
    }

    background: Rectangle {
        color: palette.window
        border.color: palette.mid
        radius: 4
    }

    contentItem: ColumnLayout {
        spacing: 12

        Text {
            text: root.text
            color: palette.windowText
            font.bold: true
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Text {
            text: root.informativeText
            color: palette.windowText
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
            visible: text.length > 0
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignRight
            spacing: 8

            Controls2.Button {
                text: root.rejectText
                visible: root.showCancel
                onClicked: root.reject()
            }

            Controls2.Button {
                text: root.acceptText
                onClicked: root.accept()
            }
        }
    }
}

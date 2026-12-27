import QtQuick
import QtQuick.Layouts

import "../GuiItems"
import Colors

PromptDialog {
    id: rootID

    required property string version

    readonly property var changes: [
        {
            "title": qsTr("Free historical walks"),
            "body": qsTr("Open Tours to turn historical photos on the map into a walking route.")
        },
        {
            "title": qsTr("Photos on the map"),
            "body": qsTr("Tap a photo marker to select its thumbnail. Double-tap to open the photo details.")
        },
        {
            "title": qsTr("Diagnostic logs"),
            "body": qsTr("If something goes wrong, you can share diagnostic logs from Settings.")
        }
    ]

    contentItem: ColumnLayout {
        spacing: 16

        Text {
            Layout.fillWidth: true

            text: qsTr("What's new in PastViewer %1").arg(rootID.version)
            wrapMode: Text.WordWrap
            color: Colors.text
            font.pixelSize: 18
            font.bold: true
        }

        Repeater {
            model: rootID.changes

            delegate: RowLayout {
                id: changeItemID

                required property var modelData

                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 6

                    implicitWidth: 8
                    implicitHeight: 8
                    radius: 4
                    color: Colors.accent
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        Layout.fillWidth: true

                        text: changeItemID.modelData.title
                        wrapMode: Text.WordWrap
                        color: Colors.text
                        font.pixelSize: 14
                        font.bold: true
                    }

                    Text {
                        Layout.fillWidth: true

                        text: changeItemID.modelData.body
                        wrapMode: Text.WordWrap
                        color: Colors.text
                        font.pixelSize: 14
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true

            Item {
                Layout.fillWidth: true
            }

            StyledButton {
                analyticsId: "changelog_dismiss"
                text: qsTr("Got it")
                onClicked: rootID.accept()
            }
        }
    }
}

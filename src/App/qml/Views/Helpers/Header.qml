import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Analytics
import Colors

ToolBar {
    id: rootID

    property Component secondaryButton
    property bool boldTitle: false
    property bool postcardStyle: false
    property bool controlsHidden: false
    property string logoFontFamily: "serif"
    property string titleFontFamily: "serif"
    property color postcardInk: Colors.postcardInk
    property color postcardText: Colors.postcardText
    property int navigationHeight: 48

    property alias label: labelID

    signal backRequested()

    implicitHeight: postcardStyle ? Math.max(86, navigationHeight + postcardTitleID.implicitHeight) : 50

    background: Rectangle {
        color: rootID.postcardStyle ? "transparent" : Colors.toolbar
    }

    RowLayout {
        anchors.fill: parent
        visible: !rootID.postcardStyle

        ToolButton {
            Accessible.name: "Back"
            implicitHeight: rootID.height
            implicitWidth: implicitHeight
            text: "←"
            font.pointSize: 20
            onClicked: {
                Analytics.TrackButton("header_back", { view: "header" })
                rootID.parent.StackView.view.pop()
            }
            background: Rectangle { color: Colors.accent }
        }

        Label {
            id: labelID
            Layout.fillWidth: true
            text: rootID.parent.title
            color: Colors.text
            wrapMode: Text.Wrap
        }

        Loader {
            sourceComponent: rootID.secondaryButton
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        visible: rootID.postcardStyle

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: rootID.navigationHeight

            ToolButton {
                Accessible.name: qsTr("Back")

                Layout.fillHeight: true
                Layout.preferredHeight: rootID.navigationHeight
                Layout.preferredWidth: 72

                text: "←"
                font.pixelSize: 24
                opacity: rootID.controlsHidden ? 0 : 1
                onClicked: {
                    Analytics.TrackButton("postcard_back", { view: "header" })
                    rootID.backRequested()
                }

                contentItem: Text {
                    text: parent.text
                    font: parent.font
                    color: rootID.postcardInk
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Item {}
            }

            Item { Layout.fillWidth: true }

            Text {
                text: "PastViewer"
                color: rootID.postcardInk
                font.family: rootID.logoFontFamily
                font.pixelSize: 28
            }

            Item { Layout.fillWidth: true }

            Image {
                Layout.alignment: Qt.AlignRight
                Layout.fillHeight: true
                Layout.preferredHeight: 80
                Layout.preferredWidth: 72
                Layout.topMargin: 10

                source: "../../resources/postage-stamp.png"
                fillMode: Image.PreserveAspectFit
                smooth: true

                Image {
                    anchors {
                        right: parent.left
                        rightMargin: -30
                        verticalCenter: parent.verticalCenter
                    }
                    width: 100
                    height: 40
                    source: "../../resources/postmark-waves.png"
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    z: -1
                    opacity: 0.3
                }
            }
        }

        Label {
            id: postcardTitleID

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: rootID.navigationHeight
            Layout.rightMargin: rootID.navigationHeight

            text: rootID.parent.title
            font.family: rootID.titleFontFamily
            font.italic: true
            font.bold: true
            font.pixelSize: 17
            color: rootID.postcardText
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }
    }
}

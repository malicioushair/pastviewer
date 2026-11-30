import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia
import QtCore

import Colors
import "../Helpers/utils.js" as Utils
import "../GuiItems"
import "Helpers"

import Analytics
import GuiController

BasePage {
    Component.onCompleted: Analytics.Track("view_opened", { view: "camera_mode" })

    id: rootID

    objectName: "cameraModePage"

    required property string imageSource
    required property int year

    property string thumbnailSource: ""
    property bool thumbnailVisible: false
    property bool thumbnailAnimationVisible: false
    property bool controlsHidden: false
    property double thumbnailScale: 0.2
    property bool savedInThisVisit: false

    QtObject {
        id: metrics

        readonly property int navigationHeight: 48
        readonly property int brandIconSize: 14
        readonly property int contentSpacing: 8
        readonly property int badgeHorizontalPadding: 20
        readonly property int badgeVerticalPadding: 8
        readonly property int controlMargin: 12
        readonly property int shutterSize: 72
        readonly property int shutterInnerInset: 12
        readonly property int thumbnailAnimationDuration: 450
        readonly property int thumbnailImageMargin: 3
        readonly property int busyIndicatorSize: 80
        readonly property int shareBadgeSize: 28
        readonly property int shareIconLeftMargin: 5
        readonly property int shareIconVerticalMargin: 6
        readonly property int shareIconRightMargin: 7
    }

    StackView.onDeactivated: {
        if (rootID.savedInThisVisit)
            GuiController.NotifyCameraModeLeft()
    }

    function triggerShutterEffect() {
        shutterAnimationID.restart()
    }

    function animateThumbnail(savedImageUrl) {
        thumbnailSource = savedImageUrl
        thumbnailVisible = false
        thumbnailAnimationVisible = true
        thumbnailAnimationID.x = 0
        thumbnailAnimationID.y = 0
        thumbnailAnimationID.width = rootID.width
        thumbnailAnimationID.height = rootID.height
        thumbnailAnimationID.radius = 0
        thumbnailShrinkAnimationID.restart()
    }

    MediaDevices {
        id: mediaDevicesID
    }

    CaptureSession {
        id: captureSessionID

        camera: Camera {
            id: cameraID
            active: true
        }

        videoOutput: videoOutputID
    }

    header: ToolBar {
        visible: !rootID.controlsHidden
        implicitHeight: brandRowID.implicitHeight + metrics.navigationHeight

        background: Rectangle { color: Colors.bg }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            Row {
                id: brandRowID

                Layout.alignment: Qt.AlignHCenter
                spacing: metrics.contentSpacing

                Image {
                    anchors.verticalCenter: parent.verticalCenter

                    width: metrics.brandIconSize
                    height: metrics.brandIconSize
                    source: "qrc:/branding/AppIcon1024x1024.png"
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }

                Label {
                    anchors.verticalCenter: parent.verticalCenter

                    text: "PastViewer"
                    color: "#123b38"
                    font.pixelSize: 12
                    font.bold: true
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: metrics.navigationHeight

                ToolButton {
                    Accessible.name: "Back"
                    anchors {
                        left: parent.left
                        verticalCenter: parent.verticalCenter
                    }

                    width: metrics.navigationHeight
                    text: "←"
                    font.pixelSize: 24
                    onClicked: rootID.goBack()
                    contentItem: Text {
                        text: parent.text
                        font: parent.font
                        color: Colors.text
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Item {}
                }

                Label {
                    anchors.centerIn: parent

                    width: Math.max(0, parent.width - 112)
                    text: rootID.title
                    color: Colors.text
                    font.pixelSize: 16
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    ColumnLayout {
        id: imagesViewID

        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            margins: 12
            topMargin: 22
        }
        spacing: metrics.contentSpacing

        Item {
            Layout.fillWidth: true
            Layout.minimumHeight: 0
            Layout.preferredHeight: imageID.sourceSize.width > 0 && imageID.sourceSize.height > 0
                    ? Math.min((imagesViewID.height - imagesViewID.spacing) / 2, width * imageID.sourceSize.height / imageID.sourceSize.width)
                    : (imagesViewID.height - imagesViewID.spacing) / 2

            Image {
                id: imageID

                anchors.fill: parent

                source: rootID.imageSource
                asynchronous: true
                fillMode: Image.PreserveAspectFit
                smooth: true
                visible: status === Image.Ready
            }

            StyledBusyIndicator {
                anchors.centerIn: parent
                visible: imageID.status !== Image.Ready
            }

            Rectangle {
                anchors {
                    left: parent.left
                    top: parent.top
                }

                radius: height / 2
                color: Colors.accent
                width: thenLabelID.implicitWidth + metrics.badgeHorizontalPadding
                height: thenLabelID.implicitHeight + metrics.badgeVerticalPadding

                Text {
                    id: thenLabelID

                    anchors.centerIn: parent
                    text: qsTr("Then · %1").arg(rootID.year)
                    color: "white"
                    font.bold: true
                }
            }
        }

        Rectangle {
            id: videoContainerID

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 80

            color: "black"
            clip: true

            VideoOutput {
                id: videoOutputID

                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectCrop
            }

            Rectangle {
                anchors {
                    left: parent.left
                    top: parent.top
                    margins: 8
                }

                radius: height / 2
                color: Colors.accent
                width: nowLabelID.implicitWidth + metrics.badgeHorizontalPadding
                height: nowLabelID.implicitHeight + metrics.badgeVerticalPadding

                Text {
                    id: nowLabelID
                    anchors.centerIn: parent
                    text: qsTr("Now")
                    color: "white"
                    font.bold: true
                }
            }

            PinchHandler {
                target: null
                enabled: cameraID.active && !rootID.controlsHidden
                onScaleChanged: (delta) => {
                    cameraID.zoomFactor = Math.max(cameraID.minimumZoomFactor,
                        Math.min(cameraID.maximumZoomFactor, cameraID.zoomFactor * delta))
                }
            }

            Label {
                anchors {
                    left: parent.left
                    leftMargin: metrics.controlMargin
                    verticalCenter: captureButtonID.verticalCenter
                }

                visible: !rootID.controlsHidden
                padding: 8
                color: "white"
                text: qsTr("%1×").arg(cameraID.zoomFactor.toFixed(1))
                background: Rectangle { color: Colors.seeThroughBlack; radius: 12 }
            }

            Button {
                anchors {
                    right: parent.right
                    rightMargin: metrics.controlMargin
                    verticalCenter: captureButtonID.verticalCenter
                }

                visible: GuiController.cameraDiagnosticsEnabled && !rootID.controlsHidden && !rootID.thumbnailVisible
                text: qsTr("Camera info")
                onClicked: cameraInfoID.open()
            }

            Rectangle {
                id: captureButtonID

                anchors {
                    bottom: parent.bottom
                    horizontalCenter: parent.horizontalCenter
                    bottomMargin: metrics.controlMargin
                }

                width: metrics.shutterSize
                height: metrics.shutterSize
                radius: width / 2
                visible: !rootID.controlsHidden
                color: "transparent"
                border.color: "white"
                border.width: 4

                Rectangle {
                    anchors.centerIn: parent
                    width: parent.width - metrics.shutterInnerInset
                    height: parent.height - metrics.shutterInnerInset
                    radius: width / 2
                    color: "white"
                    opacity: 0.45
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        rootID.triggerShutterEffect()

                        // Take screenshot of the app window
                        // Access the ApplicationWindow through the StackView's parent hierarchy
                        let window = rootID.StackView.view
                        while (window && window.parent) {
                            window = window.parent
                        }

                        rootID.controlsHidden = true
                        if (!window) {
                            console.error("Could not find window to capture")
                            rootID.controlsHidden = false
                        } else {
                            window.grabToImage((result) => {
                                const savedImageUrl = GuiController.SaveImage(result)
                                if (savedImageUrl.length > 0) {
                                    rootID.savedInThisVisit = true
                                    rootID.animateThumbnail(savedImageUrl)
                                } else {
                                    rootID.controlsHidden = false
                                }
                            })
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: cameraInfoID
        anchors.centerIn: parent
        width: Math.min(rootID.width - 24, 500)
        height: Math.min(rootID.height - 24, 400)
        modal: true
        title: qsTr("Camera info")
        standardButtons: Dialog.Close

        onOpened: {
            const format = cameraID.cameraFormat
            const size = format.resolution
            let lines = [qsTr("Selected format: %1×%2, up to %3 fps")
                .arg(size.width).arg(size.height).arg(format.maxFrameRate.toFixed(1)),
                qsTr("Available cameras:")]
            const devices = mediaDevicesID.videoInputs
            for (let i = 0; i < devices.length; ++i) {
                const device = devices[i]
                lines.push(device.description + " | ID: " + device.id.toString())
            }
            lines.push(GuiController.GetCameraDiagnostics(cameraID.cameraDevice.id.toString()))
            cameraInfoTextID.text = lines.join("\n")
        }

        ScrollView {
            anchors.fill: parent
            clip: true
            contentWidth: availableWidth

            TextArea {
                id: cameraInfoTextID
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
            }
        }
    }

    // Camera shutter flash effect
    Rectangle {
        id: shutterFlashID
        anchors.fill: parent
        color: "white"
        opacity: 0
        visible: opacity > 0
        z: 1000

        SequentialAnimation {
            id: shutterAnimationID
            running: false

            NumberAnimation {
                target: shutterFlashID
                property: "opacity"
                from: 0
                to: 1
                duration: 50
            }
            NumberAnimation {
                target: shutterFlashID
                property: "opacity"
                from: 1
                to: 0
                duration: 150
            }
        }
    }

    Rectangle {
        id: thumbnailAnimationID

        visible: rootID.thumbnailAnimationVisible
        z: 999
        clip: true
        color: Colors.toolbar
        border {
            color: Colors.border
            width: visible ? 1 : 0
        }

        Image {
            id: thumbnailImageID

            anchors {
                fill: parent
                margins: parent.radius > 0 ? metrics.thumbnailImageMargin : 0
            }
            source: rootID.thumbnailSource
            asynchronous: true
            fillMode: Image.PreserveAspectCrop
            cache: false
            visible: status === Image.Ready
        }

        StyledBusyIndicator {
            anchors.centerIn: parent
            implicitWidth: metrics.busyIndicatorSize
            implicitHeight: implicitWidth
            visible: thumbnailImageID.status !== thumbnailImageID
        }
    }

    ParallelAnimation {
        id: thumbnailShrinkAnimationID

        NumberAnimation {
            target: thumbnailAnimationID
            property: "x"
            to: thumbnailButtonID.x
            duration: metrics.thumbnailAnimationDuration
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: thumbnailAnimationID
            property: "y"
            to: thumbnailButtonID.y
            duration: metrics.thumbnailAnimationDuration
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: thumbnailAnimationID
            property: "width"
            to: rootID.width * rootID.thumbnailScale
            duration: metrics.thumbnailAnimationDuration
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: thumbnailAnimationID
            property: "height"
            to: rootID.height * rootID.thumbnailScale
            duration: metrics.thumbnailAnimationDuration
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: thumbnailAnimationID
            property: "radius"
            to: thumbnailButtonID.radius
            duration: metrics.thumbnailAnimationDuration
            easing.type: Easing.OutCubic
        }

        onFinished: {
            rootID.controlsHidden = false
            rootID.thumbnailAnimationVisible = false
            rootID.thumbnailVisible = true
            Utils.setTimeout(() => { rootID.thumbnailVisible = false }, 3000)
        }
    }

    Rectangle {
        id: thumbnailButtonID

        anchors {
            right: parent.right
            bottom: parent.bottom
            margins: 20
        }

        width: rootID.width * rootID.thumbnailScale
        height: rootID.height * rootID.thumbnailScale
        radius: 10
        visible: rootID.thumbnailVisible && !rootID.controlsHidden
        clip: true
        color: Colors.toolbar
        border {
            color: Colors.border
            width: 1
        }

        Image {
            id: thumbnailButtonImageID

            anchors {
                fill: parent
                margins: metrics.thumbnailImageMargin
            }
            source: rootID.thumbnailSource
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: false
            visible: status === Image.Ready
        }

        StyledBusyIndicator {
            anchors.centerIn: parent
            implicitWidth: metrics.busyIndicatorSize
            implicitHeight: implicitWidth
            visible: thumbnailButtonImageID.status !== Image.Ready
        }

        Rectangle {
            id: shareBadgeID

            anchors {
                top: parent.top
                right: parent.right
                margins: 6
            }

            width: metrics.shareBadgeSize
            height: metrics.shareBadgeSize
            radius: width / 4
            color: Colors.toolbar
            opacity: 0.92
            border {
                color: Colors.border
                width: 1
            }

            Image {
                id: shareBadgeImageID

                anchors {
                    fill: parent
                    leftMargin: metrics.shareIconLeftMargin
                    topMargin: metrics.shareIconVerticalMargin
                    rightMargin: metrics.shareIconRightMargin
                    bottomMargin: metrics.shareIconVerticalMargin
                }
                source: "../resources/share.png"
                fillMode: Image.PreserveAspectFit
                visible: status === Image.Ready
            }

            StyledBusyIndicator {
                anchors {
                    fill: parent
                    leftMargin: metrics.shareIconLeftMargin
                    topMargin: metrics.shareIconVerticalMargin
                    rightMargin: metrics.shareIconRightMargin
                    bottomMargin: metrics.shareIconVerticalMargin
                }
                visible: shareBadgeImageID.status !== Image.Ready
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: GuiController.ShareImage()
        }
    }


}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia
import QtCore

import Colors
import "../Helpers/utils.js" as Utils
import "../Helpers"
import "../GuiItems"
import "Helpers"

import Analytics
import GuiController

BasePage {
    Component.onCompleted: Analytics.Track("view_opened", { view: "camera_mode" })

    id: rootID

    objectName: "cameraModePage"

    blocksTipsPrompt: cameraOnboardingID.active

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
        readonly property int contentSpacing: 18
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

    ColumnLayout {
        id: imagesViewID

        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            margins: 12
            topMargin: 6
        }
        spacing: metrics.contentSpacing

        Item {
            Layout.fillWidth: true
            Layout.minimumHeight: 0
            Layout.preferredHeight: imageID.sourceSize.width > 0 && imageID.sourceSize.height > 0
                    ? Math.min((imagesViewID.height - imagesViewID.spacing) / 2, width * imageID.sourceSize.height / imageID.sourceSize.width)
                    : (imagesViewID.height - imagesViewID.spacing) / 2

            FramedImage {
                anchors.fill: parent
                frameForContent: true
                frameEnabled: imageID.status === Image.Ready

                Flickable {
                    id: photoViewportID

                    anchors.fill: parent
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    contentWidth: imageID.width
                    contentHeight: imageID.height
                    interactive: contentWidth > width || contentHeight > height

                    function centerImage() {
                        contentX = Math.max(0, (contentWidth - width) / 2)
                        contentY = Math.max(0, (contentHeight - height) / 2)
                    }

                    onWidthChanged: Qt.callLater(centerImage)
                    onHeightChanged: Qt.callLater(centerImage)
                    onContentWidthChanged: Qt.callLater(centerImage)
                    onContentHeightChanged: Qt.callLater(centerImage)

                    Image {
                        id: imageID

                        readonly property real imageScale: sourceSize.width > 0 && sourceSize.height > 0
                                ? Math.max(photoViewportID.width / sourceSize.width, photoViewportID.height / sourceSize.height)
                                : 0

                        width: sourceSize.width * imageScale
                        height: sourceSize.height * imageScale
                        source: rootID.imageSource
                        asynchronous: true
                        smooth: true
                        visible: status === Image.Ready
                    }
                }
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

                anchors.margins: 8
                radius: 2
                color: Colors.postcardInk
                width: thenLabelID.implicitWidth + metrics.badgeHorizontalPadding
                height: thenLabelID.implicitHeight + metrics.badgeVerticalPadding

                Text {
                    id: thenLabelID

                    anchors.centerIn: parent
                    text: qsTr("Then · %1").arg(rootID.year)
                    color: Colors.postcardPaper
                    font.family: rootID.postcardSerifFamily
                    font.bold: true
                }
            }
        }

        FramedImage {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 80

            frameForContent: true

            Rectangle {
                id: videoContainerID

                anchors.fill: parent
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

                    radius: 2
                    color: Colors.postcardInk
                    width: nowLabelID.implicitWidth + metrics.badgeHorizontalPadding
                    height: nowLabelID.implicitHeight + metrics.badgeVerticalPadding

                    Text {
                        id: nowLabelID
                        anchors.centerIn: parent
                        text: qsTr("Now")
                        color: Colors.postcardPaper
                        font.family: rootID.postcardSerifFamily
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

                Rectangle {
                    id: zoomControlID

                    readonly property var presets: {
                        const min = cameraID.minimumZoomFactor
                        const max = cameraID.maximumZoomFactor
                        return [min, 1, 2, 3].filter((value, index, values) =>
                            true
                            && value >= min
                            && value <= max
                            && values.indexOf(value) === index)
                    }
                    readonly property real pixelsPerZoom: 120
                    property bool adjusting: false
                    property real initialZoom: 1
                    property real initialX: 0
                    property int lastHapticTick: 0
                    property real selectedPreset: {
                        let nearest = -1
                        let distance = Infinity
                        for (let value of presets) {
                            if (value >= cameraID.minimumZoomFactor && value <= cameraID.maximumZoomFactor
                                    && Math.abs(value - cameraID.zoomFactor) < distance) {
                                nearest = value
                                distance = Math.abs(value - cameraID.zoomFactor)
                            }
                        }
                        return nearest
                    }

                    function setZoom(value) {
                        cameraID.zoomFactor = Math.max(cameraID.minimumZoomFactor,
                            Math.min(cameraID.maximumZoomFactor, value))
                    }

                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: captureButtonID.top
                    anchors.bottomMargin: 10
                    width: adjusting ? Math.max(0, parent.width - 2 * metrics.controlMargin)
                                     : 120
                    height: 35
                    radius: height / 2
                    color: Colors.seeThroughBlack
                    visible: !rootID.controlsHidden && !rootID.thumbnailVisible

                    Behavior on width { NumberAnimation { duration: 150 } }
                    Behavior on height { NumberAnimation { duration: 150 } }

                    Row {
                        anchors.fill: parent
                        anchors.margins: 4
                        visible: !zoomControlID.adjusting

                        Repeater {
                            model: zoomControlID.presets

                            Item {
                                required property real modelData
                                readonly property bool supported: modelData >= cameraID.minimumZoomFactor && modelData <= cameraID.maximumZoomFactor
                                readonly property bool selected: supported && Math.abs(cameraID.zoomFactor - modelData) < 0.05

                                width: parent.width / zoomControlID.presets.length
                                height: parent.height

                                Rectangle {
                                    anchors.fill: parent
                                    radius: height / 2
                                    color: Colors.seeThroughBlack
                                    visible: parent.selected
                                }

                                Text {
                                    readonly property string zoomLevelText: parent.selected ? "%1x" : "%1"
                                    anchors.centerIn: parent
                                    color: Colors.postcardPaper
                                    opacity: parent.supported ? 1 : 0.4 // can be not supported?
                                    font.pixelSize: 12
                                    text: qsTr(zoomLevelText).arg(Number(parent.modelData.toFixed(1)))
                                }
                            }
                        }
                    }

                    Item {
                        anchors {
                            fill: parent
                            rightMargin: 10
                            leftMargin: 10
                        }

                        clip: true
                        visible: zoomControlID.adjusting

                        Repeater {
                            model: 41
                            delegate: Rectangle {
                                required property int index
                                readonly property real tickValue: (Math.floor(cameraID.zoomFactor * 10) + index - 20) / 10
                                readonly property bool major: Math.round(tickValue * 10) % 10 === 0

                                x: parent.width / 2 + (tickValue - cameraID.zoomFactor) * zoomControlID.pixelsPerZoom
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 5
                                width: major ? 2 : 1
                                height: major ? 18 : 9
                                color: Colors.postcardPaper
                                visible: tickValue >= cameraID.minimumZoomFactor && tickValue <= cameraID.maximumZoomFactor
                            }
                        }

                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            width: 3
                            height: 24
                            radius: 1.5
                            color: Colors.accent
                        }
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.top
                        anchors.bottomMargin: 4
                        color: Colors.postcardPaper
                        text: qsTr("%1×").arg(cameraID.zoomFactor.toFixed(1))
                        visible: (true
                                && zoomControlID.adjusting
                                && zoomControlID.selectedPreset >= 0)
                                || Math.abs(cameraID.zoomFactor - zoomControlID.selectedPreset) >= 0.05
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: cameraID.active && cameraID.maximumZoomFactor > cameraID.minimumZoomFactor
                        preventStealing: true
                        pressAndHoldInterval: 200

                        onPressAndHold: (mouse) => {
                            zoomControlID.initialX = mapToItem(videoContainerID, mouse.x, mouse.y).x
                            zoomControlID.initialZoom = cameraID.zoomFactor
                            zoomControlID.lastHapticTick = Math.round(cameraID.zoomFactor * 10)
                            zoomControlID.adjusting = true
                        }
                        onPositionChanged: (mouse) => {
                            if (zoomControlID.adjusting) {
                                const x = mapToItem(videoContainerID, mouse.x, mouse.y).x
                                const value = Math.max(cameraID.minimumZoomFactor, Math.min(cameraID.maximumZoomFactor,
                                    zoomControlID.initialZoom - (x - zoomControlID.initialX) / zoomControlID.pixelsPerZoom))
                                const tick = Math.round(value * 10)
                                const previousTick = zoomControlID.lastHapticTick
                                if (tick !== previousTick) {
                                    const major = tick > previousTick
                                            ? Math.floor(tick / 10) > Math.floor(previousTick / 10)
                                            : Math.ceil(tick / 10) < Math.ceil(previousTick / 10)
                                    GuiController.PlaySelectionHaptic(major)
                                    zoomControlID.lastHapticTick = tick
                                }
                                zoomControlID.setZoom(value)
                            }
                        }
                        onReleased: zoomControlID.adjusting = false
                        onCanceled: zoomControlID.adjusting = false
                        onClicked: (mouse) => {
                            const index = Math.min(zoomControlID.presets.length - 1,
                                Math.floor(mouse.x / width * zoomControlID.presets.length))
                            const value = zoomControlID.presets[index]
                            if (value >= cameraID.minimumZoomFactor && value <= cameraID.maximumZoomFactor)
                                zoomControlID.setZoom(value)
                        }
                    }
                }

                BaseButton {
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
                    border.color: Colors.postcardPaper
                    border.width: 3

                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width - metrics.shutterInnerInset
                        height: parent.height - metrics.shutterInnerInset
                        radius: width / 2
                        color: Colors.postcardInk
                        border.color: Colors.postcardPaper
                        border.width: 2
                    }

                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width - 20
                        height: width
                        radius: width / 2
                        color: Colors.postcardPaper
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            Analytics.TrackButton("camera_shutter", { view: "camera_mode" })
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
    }

    OnboardingOverlay {
        id: cameraOnboardingID

        anchors.fill: parent
        z: 100
        completionKey: "CameraModeIntro"
        active: !GuiController.IsOnboardingStepCompleted(completionKey)
        topped: currentIndex > 0
        highlightSteps: [
            { "target": photoViewportID, "stepIndex": 0 },
            { "target": zoomControlID, "stepIndex": 1 },
            { "target": captureButtonID, "stepIndex": 2 }
        ]
        steps: [
            {
                "title": qsTr("Compare then and now"),
                "body": qsTr("Use the historical photo above to frame today's view. Drag the photo to see more when it is cropped.")
            },
            {
                "title": qsTr("Adjust the zoom"),
                "body": qsTr("Pinch the camera view or tap a zoom level. Press and hold a zoom level, then drag for finer control.")
            },
            {
                "title": qsTr("Capture your postcard"),
                "body": qsTr("Tap the shutter to save the historical photo and today's view together.")
            }
        ]
    }

    Connections {
        target: GuiController

        function onOnboardingReset() {
            cameraOnboardingID.currentIndex = 0
            cameraOnboardingID.active = !GuiController.IsOnboardingStepCompleted(cameraOnboardingID.completionKey)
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
            const selectedDevice = cameraID.cameraDevice
            const selectedId = selectedDevice ? String(selectedDevice.id) : ""
            let lines = [GuiController.GetCameraDiagnostics(selectedId),
                         qsTr("Qt zoom range: %1–%2, current: %3")
                             .arg(cameraID.minimumZoomFactor).arg(cameraID.maximumZoomFactor).arg(cameraID.zoomFactor)]
            const format = cameraID.cameraFormat
            if (format && format.resolution) {
                const size = format.resolution
                lines.push(qsTr("Selected format: %1×%2, up to %3 fps")
                    .arg(size.width).arg(size.height).arg(format.maxFrameRate.toFixed(1)))
            }
            lines.push(qsTr("Available cameras:"))
            const devices = mediaDevicesID.videoInputs
            for (let i = 0; i < devices.length; ++i) {
                const device = devices[i]
                lines.push(device.description + " | ID: " + device.id.toString())
            }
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
            onClicked: {
                Analytics.TrackButton("camera_share", { view: "camera_mode" })
                GuiController.ShareImage()
            }
        }
    }


}

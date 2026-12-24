import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

import "../GuiItems"
import "../Helpers"
import Colors
import "Helpers"

import Analytics
import TourController
import GuiController

BasePage {
    Component.onCompleted: {
        Analytics.Track("view_opened", { view: "tour_stop_info" })
        if (TourController.currentTour.generated)
            Analytics.VisitAutoTourStop(rootID.tourStop.sequenceNumber)
    }

    id: rootID

    required property var tourStop
    readonly property var photo: tourStop.photos.length > 0 && stopImagesViewID.currentIndex >= 0
        ? tourStop.photos[stopImagesViewID.currentIndex] : null
    property bool audioControlsOpen: false
    property bool narrationActive: false
    readonly property bool hasNarration: rootID.tourStop.audioUrl.length > 0

    title: qsTr("Stop Details")

    function stopNarration() {
        narrationActive = false
        narrationPlayerID.stop()
    }

    StackView.onDeactivating: stopNarration()
    Component.onDestruction: narrationPlayerID.stop()

    MediaPlayer {
        id: narrationPlayerID

        audioOutput: AudioOutput {}
        loops: MediaPlayer.Infinite

        onMediaStatusChanged: function(status) {
            if (false
                || !rootID.narrationActive
                || status !== MediaPlayer.EndOfMedia
                || duration <= 0)
                return

            position = 0
            play()
        }
    }

    Connections {
        target: GuiController

        function onOnboardingReset() {
            stopInfoOnboardingID.currentIndex = 0
            stopInfoOnboardingID.active = !GuiController.IsOnboardingStepCompleted(stopInfoOnboardingID.completionKey)
        }
    }

    OnboardingOverlay {
        id: stopInfoOnboardingID

        anchors.fill: parent
        z: 1000

        completionKey: "TourStopInfoIntro"
        active: !GuiController.IsOnboardingStepCompleted(completionKey)
        topped: currentIndex > 0

        highlightSteps: {
            const highlights = []
            if (rootID.hasNarration)
                highlights.push({ target: rootID.audioControlsOpen ? playPauseButtonID : listenButtonID, stepIndex: 1 })
            highlights.push({ target: nextStopButtonID, stepIndex: rootID.hasNarration ? 2 : 1 })
            return highlights
        }

        steps: {
            const tutorialSteps = [
                {
                    "title": qsTr("Explore this stop"),
                    "body": rootID.tourStop.imageUrls.length > 1
                        ? qsTr("Swipe through the photos and read the description to learn about this place. Double-tap a photo to open it for a closer look.")
                        : qsTr("Read the description to learn about this place. Double-tap the photo to open it for a closer look.")
                }
            ]
            if (rootID.hasNarration) {
                tutorialSteps.push({
                    "title": qsTr("Listen to the story"),
                    "body": qsTr("Tap Listen to play the narration. You can then pause or resume playback and drag the slider to move through the recording.")
                })
            }
            tutorialSteps.push({
                "title": qsTr("Continue your tour"),
                "body": qsTr("Tap the right arrow to return to the map and select the next stop. Audio stops when you leave this page.")
            })
            return tutorialSteps
        }
    }

    ColumnLayout {
        id: contentLayoutID

        anchors {
            fill: parent
            margins: 10
        }

        Item {
            Layout.minimumHeight: 0
            Layout.preferredHeight: contentLayoutID.height * 0.5
            Layout.fillHeight: true
            Layout.fillWidth: true

            ListView {
                id: stopImagesViewID

                anchors.fill: parent
                model: rootID.tourStop.imageUrls
                orientation: ListView.Horizontal
                spacing: 8
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                snapMode: ListView.SnapOneItem
                highlightRangeMode: ListView.StrictlyEnforceRange
                preferredHighlightBegin: 0
                preferredHighlightEnd: 0
                highlightMoveDuration: 0


                delegate: Item {
                    id: delegateID

                    required property var modelData

                    width: stopImagesViewID.width
                    height: stopImagesViewID.height

                    FramedImage {
                        id: stopImageID

                        anchors.fill: parent

                        source: delegateID.modelData
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                        visible: status === Image.Ready

                        TapHandler {
                            onDoubleTapped: mainWindowID.openInspectPhotos(parent.source)
                        }
                    }

                    StyledBusyIndicator {
                        anchors.centerIn: parent

                        implicitHeight: 80
                        implicitWidth: implicitHeight
                        visible: stopImageID.status !== Image.Ready
                    }
                }
            }

            Label {
                anchors {
                    top: parent.top
                    right: parent.right
                    margins: 10
                }

                visible: stopImagesViewID.count > 1
                text: qsTr("%1 / %2").arg(stopImagesViewID.currentIndex + 1).arg(stopImagesViewID.count)
                color: "white"
                font.bold: true
                padding: 8

                background: Rectangle {
                    radius: 8
                    color: Colors.seeThroughBlack
                }
            }
        }

        PageIndicator {
            Layout.alignment: Qt.AlignHCenter

            // Keep long galleries compact; the counter remains visible.
            visible: count > 1 && count <= 7
            count: stopImagesViewID.count
            currentIndex: stopImagesViewID.currentIndex

            delegate: Rectangle {
                required property int index

                implicitWidth: 8
                implicitHeight: 8
                radius: 4
                color: index === stopImagesViewID.currentIndex
                    ? Colors.accent : Colors.toolbar
            }
        }

        Label {
            Layout.fillWidth: true

            text: rootID.photo ? (rootID.photo.title || qsTr("Historical photograph")) : rootID.tourStop.title
            textFormat: rootID.photo ? Text.PlainText : Text.AutoText
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            font.bold: true
            font.pixelSize: 20
        }

        ScrollView {
            id: descriptionScrollViewID

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            Layout.preferredHeight: contentLayoutID.height * 0.4
            Layout.maximumHeight: descriptionLabelID.implicitHeight

            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical: ScrollBar {
                id: descriptionScrollBarID

                parent: descriptionScrollViewID
                anchors {
                    top: parent.top
                    bottom: parent.bottom
                    right: parent.right
                }
                orientation: Qt.Vertical
                policy: ScrollBar.AsNeeded
                visible: size < 1.0
                padding: 2
                implicitWidth: 8

                contentItem: Rectangle {
                    implicitWidth: 4
                    implicitHeight: 24
                    radius: width / 2
                    color: Colors.text
                    opacity: descriptionScrollBarID.pressed ? 0.6 : 0.25
                }
                background: Item {}
            }

            Label {
                id: descriptionLabelID

                width: descriptionScrollViewID.availableWidth
                rightPadding: descriptionScrollViewID.effectiveScrollBarWidth
                text: rootID.photo ? qsTr("%1").arg(rootID.photo.year)
                    : rootID.tourStop.description
                wrapMode: Text.WordWrap
            }
        }

        StyledButton {
            Layout.fillWidth: true

            visible: !!rootID.photo
            text: qsTr("Recreate this photograph")
            onClicked: {
                rootID.StackView.view.push("CameraMode.qml", {
                    imageSource: rootID.photo.originalUrl,
                    title: rootID.photo.title,
                    year: rootID.photo.year
                })
                Analytics.Track("auto_tour_camera_opened")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            StyledButton {
                analyticsId: "tour_stop_listen"
                id: listenButtonID

                Layout.preferredHeight: 50

                visible: !rootID.audioControlsOpen && rootID.hasNarration
                text: qsTr("Listen")
                onClicked: {
                    rootID.audioControlsOpen = true
                    rootID.narrationActive = true
                    narrationPlayerID.source = rootID.tourStop.audioUrl
                    narrationPlayerID.play()
                }
            }

            BaseButton {
                id: playPauseButtonID
                analyticsId: playPauseButtonID.playing ? "tour_stop_pause" : "tour_stop_play"
                analyticsProperties: ({ view: "tour_stop_info" })

                readonly property bool playing: narrationPlayerID.playbackState === MediaPlayer.PlayingState

                Layout.preferredWidth: 50
                Layout.preferredHeight: 50

                visible: rootID.audioControlsOpen
                padding: 0
                text: playing ? "\u23F8" : "\u25B6" // pause and play icons

                background: Rectangle {
                    radius: width / 2
                    color: playPauseButtonID.pressed ? Colors.accentAlt : Colors.accent
                    border.color: Colors.border
                    border.width: 2

                    Behavior on color {
                        ColorAnimation {
                            duration: 150
                        }
                    }
                }

                contentItem: Text {
                    text: playPauseButtonID.text
                    color: "white"
                    font.pixelSize: 18
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                onClicked: {
                    if (playPauseButtonID.playing)
                        narrationPlayerID.pause()
                    else
                        narrationPlayerID.play()
                }
            }

            Slider {
                id: timelineSliderID

                visible: rootID.audioControlsOpen
                Layout.fillWidth: true
                Layout.preferredHeight: 50

                from: 0
                to: narrationPlayerID.duration > 0 ? narrationPlayerID.duration : 1
                enabled: narrationPlayerID.seekable && narrationPlayerID.duration > 0

                Binding on value {
                    value: narrationPlayerID.position
                    when: !timelineSliderID.pressed
                }

                onMoved: narrationPlayerID.position = value

                background: StyledSliderTrack {
                    control: timelineSliderID
                    fillTo: timelineSliderID.visualPosition
                }

                handle: StyledSliderHandle {
                    control: timelineSliderID
                    pressed: timelineSliderID.pressed
                    visualPosition: timelineSliderID.visualPosition
                }
            }

            Item {
                visible: !rootID.audioControlsOpen
                Layout.fillWidth: true
            }

            StyledButton {
                analyticsId: "tour_stop_next"
                id: nextStopButtonID

                Layout.preferredHeight: 50

                text: qsTr(">")
                onClicked: {
                    rootID.goBack()
                    TourController.HighlightNextStop()
                }
            }
        }
    }
}

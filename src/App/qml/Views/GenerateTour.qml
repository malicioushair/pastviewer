import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtPositioning

import Analytics
import AutoTourController
import Colors
import PastVuModelController
import "../GuiItems"

BasePage {
    id: rootID

    required property geoCoordinate mapCenter
    readonly property var source: PastVuModelController.GetPositionSource()
    readonly property bool hasFix: !!source && source.positionAvailable && source.coordinate.isValid
    readonly property geoCoordinate start: currentLocationID.checked && hasFix ? source.coordinate : mapCenter
    readonly property bool busy: AutoTourController.state === AutoTourController.SelectingCandidates
        || AutoTourController.state === AutoTourController.CalculatingRoute

    onHasFixChanged: {
        if (!hasFix)
            currentLocationID.checked = false
    }

    title: qsTr("Historical walk")

    Component.onCompleted: {
        AutoTourController.Cancel()
        Analytics.Track("auto_tour_opened")
    }
    StackView.onDeactivating: {
        if (busy)
            AutoTourController.Cancel("navigation")
    }
    StackView.onRemoved: AutoTourController.Cancel("navigation")

    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationSuspended && rootID.busy)
                AutoTourController.Cancel("suspended")
        }
    }

    Connections {
        target: AutoTourController

        function onGenerated(latencyMs) {
            const tour = AutoTourController.generatedTour
            Analytics.Track("auto_tour_generated", {
                estimated_seconds: tour.estimatedSeconds, distance_m: tour.distance,
                stop_count: tour.stopCount, latency_ms: latencyMs
            })
            mainWindowID.openTourInfoView(tour)
        }

        function onGenerationCancelled(reason, latencyMs) {
            Analytics.Track("auto_tour_generation_cancelled", { reason: reason, latency_ms: latencyMs })
        }

        function onGenerationFailed(reason, latencyMs) {
            Analytics.Track("auto_tour_generation_failed", { reason: reason, latency_ms: latencyMs })
        }
    }

    ScrollView {
        id: scrollID

        anchors {
            fill: parent
            margins: 18
        }
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scrollID.availableWidth
            spacing: 16

            Label {
                Layout.fillWidth: true
                text: qsTr("%1 minutes · Free").arg(AutoTourController.requestedMinutes)
                font {
                    family: rootID.postcardSerifFamily
                    pixelSize: 22
                    bold: true
                }
                color: Colors.postcardInk
            }
            Label {
                Layout.fillWidth: true

                wrapMode: Text.WordWrap
                text: qsTr("Explore up to %1 stops on foot. Your walk uses historical photos loaded on the map and includes time to look around.")
                    .arg(AutoTourController.targetStops)
            }
            Label {
                font.bold: true
                text: qsTr("Starting point")
            }
            StyledCheckBox {
                id: currentLocationID

                enabled: rootID.hasFix && !rootID.busy
                opacity: enabled ? 1 : 0.55
                checked: false
                text: qsTr("Use my current location")
            }
            Label {
                Layout.fillWidth: true

                wrapMode: Text.WordWrap
                text: currentLocationID.checked ? qsTr("Current location")
                    : qsTr("Your walk starts at the centre of the map view.")
            }
            Label {
                Layout.fillWidth: true

                wrapMode: Text.WordWrap
                visible: !currentLocationID.checked
                text: rootID.hasFix ? qsTr("Move the map before opening this page to choose a different start.")
                    : qsTr("Current location unavailable. You can still start from the map centre.")
            }
            Label {
                Layout.fillWidth: true

                wrapMode: Text.WordWrap
                visible: rootID.busy || AutoTourController.state === AutoTourController.Failed
                text: rootID.busy
                    ? (AutoTourController.state === AutoTourController.SelectingCandidates
                        ? qsTr("Selecting photos…") : qsTr("Calculating walking route…"))
                    : AutoTourController.errorMessage
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.StyledText
                //: %1 is a link to OpenStreetMap.
                text: qsTr("Your first walk in an area downloads nearby street data from %1. This may use tens of MB.")
                    .arg('<a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a>')
                onLinkActivated: link => Qt.openUrlExternally(link)
            }
            StyledButton {
                Layout.fillWidth: true

                text: rootID.busy ? qsTr("Cancel") : qsTr("Generate walk")
                enabled: rootID.busy || (rootID.start.isValid && (!currentLocationID.checked || rootID.hasFix))
                onClicked: {
                    if (rootID.busy) {
                        AutoTourController.Cancel("button")
                        return
                    }
                    Analytics.Track("auto_tour_generation_requested", { requested_minutes: AutoTourController.requestedMinutes })
                    AutoTourController.Generate(rootID.start)
                }
            }
        }
    }
}

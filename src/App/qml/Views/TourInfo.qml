import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import "../GuiItems"
import "../Helpers"
import Colors
import "Helpers"

import Analytics
import GuiController
import PurchaseController
import TourController

BasePage {
    id: rootID

    required property var tour

    readonly property int secondsPerMinute: 60
    readonly property bool generated: tour.generated === true
    property bool isOwned: tour.purchaseInfo.paid !== true
    property bool purchasePending: !generated && PurchaseController.IsTourPurchasePending(tour.id)
    property bool purchaseSucceeded: false

    readonly property var tourProperties: generated ? { tour_origin: "generated" } : PurchaseController.TourAnalyticsProperties(tour)
    readonly property var viewProperties: Object.assign({ view: "tour_info" }, tourProperties)
    property bool ownershipChecked: false
    property bool offerViewed: false
    property bool unlockTapped: false
    readonly property bool offerAvailable: true
        && StackView.status === StackView.Active
        && ownershipChecked
        && unlockTourButtonID.visible
        && unlockTourButtonID.enabled
        && !!tourProperties.product_id

    onOfferAvailableChanged: {
        if (offerAvailable && !offerViewed) {
            offerViewed = true
            Analytics.Track("tour_offer_viewed", tourProperties)
        }
    }

    StackView.onRemoved: {
        if (offerViewed && !unlockTapped && !isOwned && !purchasePending)
            Analytics.Track("tour_offer_dismissed", tourProperties)
    }

    title: generated ? qsTr("Walk preview") : qsTr("Tour Info")

    Connections {
        target: GuiController

        function onOnboardingReset() {
            tourInfoOnboardingID.currentIndex = 0
            tourInfoOnboardingID.active = !rootID.generated && !GuiController.IsOnboardingStepCompleted(tourInfoOnboardingID.completionKey)
        }
    }

    OnboardingOverlay {
        id: tourInfoOnboardingID

        anchors.fill: parent
        z: 1000

        completionKey: "TourInfoIntro"
        active: !rootID.generated && !GuiController.IsOnboardingStepCompleted(completionKey)
        topped: currentIndex === 1 || currentIndex === 2
        topInset: 10

        // Keep the distance and stop count in view while the overlay blocks scrolling.
        Binding {
            target: detailsID
            property: "contentY"
            when: tourInfoOnboardingID.active && tourInfoOnboardingID.currentIndex === 1
            value: Math.max(0, detailsID.contentHeight - detailsID.height)
        }

        highlightSteps: [
            { target: tourInfoPanelID.controlsItem, stepIndex: 1 },
            { target: purchaseActionsID.visible ? unlockTourButtonID : startTourButtonID, stepIndex: 2 },
        ]

        steps: [
            {
                "title": qsTr("Get to know the tour"),
                "body": qsTr("Look at the cover photo and read the description to discover what this tour is about.")
            },
            {
                "title": qsTr("Plan your walk"),
                "body": qsTr("Here you see distance and the number of stops the tour has.")
            },
            {
                "title": qsTr("Start exploring"),
                "body": purchaseActionsID.visible
                    ? qsTr("Tap Unlock tour to purchase this tour.")
                    : qsTr("Tap Start tour to open the map with this tour's route and stops.")
            }
        ]
    }

    ColumnLayout {
        anchors {
            fill: parent
            margins: 10
        }

        Flickable {
            id: detailsID

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            clip: true
            contentWidth: width
            contentHeight: detailsLayoutID.implicitHeight
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: detailsLayoutID

                width: detailsID.width
                spacing: 10

                FramedImage {
                    id: tourInfoImageID

                    readonly property real heightLimit: rootID.generated
                        ? Math.min(150, rootID.availableHeight * 0.23)
                        : rootID.availableHeight * 0.35

                    Layout.fillWidth: true
                    Layout.margins: 5
                    Layout.preferredHeight: sourceSize.width > 0
                        ? Math.min(heightLimit, width * sourceSize.height / sourceSize.width)
                        : 0

                    source: rootID.tour.imageUrl
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    visible: status === Image.Ready
                }

                StyledBusyIndicator {
                    Layout.preferredWidth: 80
                    Layout.preferredHeight: 80
                    Layout.alignment: Qt.AlignHCenter
                    visible: tourInfoImageID.status === Image.Loading
                }

                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: rootID.tour.title
                    font.bold: true
                    font.pixelSize: 20
                }

                Label {
                    Layout.fillWidth: true
                    visible: !rootID.generated
                    text: rootID.tour.description
                    wrapMode: Text.Wrap
                }

                Label {
                    Layout.fillWidth: true
                    visible: rootID.generated
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: qsTr("%1 min · %2 m · %3 stops").arg(Math.ceil(rootID.tour.estimatedSeconds / rootID.secondsPerMinute))
                        .arg(rootID.tour.distance).arg(rootID.tour.stopCount)
                }

                Label {
                    Layout.fillWidth: true
                    visible: rootID.generated
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: qsTr("Historical photos · %1").arg(rootID.tour.firstYear === rootID.tour.lastYear
                        ? rootID.tour.firstYear : qsTr("%1–%2").arg(rootID.tour.firstYear).arg(rootID.tour.lastYear))
                }

                Repeater {
                    model: rootID.generated ? rootID.tour.stops : []
                    delegate: Label {
                        required property var modelData

                        Layout.fillWidth: true
                        padding: 6
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        text: qsTr("%1. %2").arg(modelData.sequenceNumber).arg(modelData.title)
                    }
                }

                TourInfoPanel {
                    id: tourInfoPanelID

                    Layout.fillWidth: true
                    Layout.preferredHeight: 100
                    mode: GuiController.TourInfoMode.Info
                    stopCount: rootID.tour.stopCount
                    distance: rootID.tour.distance
                    visible: !rootID.generated
                }
            }
        }

        StyledButton {
            analyticsId: "tour_start"
            analyticsProperties: rootID.viewProperties
            id: startTourButtonID

            Layout.fillWidth: true
            Layout.preferredHeight: 50

            text: rootID.generated ? qsTr("Start walk") : qsTr("Start tour")
            visible: !purchaseActionsID.visible
            onClicked: {
                if (!TourController.IsTourValid(rootID.tour))
                    return

                Analytics.ExitAutoTour()
                if (rootID.generated)
                    Analytics.StartAutoTour(rootID.tour.stopCount)
                TourController.currentTour = rootID.tour
                mainWindowID.toMainPage()
                GuiController.ChangeMapMode(GuiController.MapMode.DisplayTour)
            }
        }

        Connections {
            target: rootID.generated ? null : PurchaseController

            function onTourPurchaseSucceeded(tourId) {
                if (rootID.tour.id !== tourId)
                    return

                rootID.purchasePending = false
                rootID.purchaseSucceeded = true
                rootID.isOwned = true
            }

            function onTourPurchasePending(tourId) {
                if (rootID.tour.id !== tourId)
                    return

                rootID.purchasePending = true
            }

            function onTourPurchasePendingCleared(tourId) {
                if (rootID.tour.id !== tourId)
                    return

                rootID.purchasePending = false
            }

            function onTourOwned(tourId, owned) {
                if (rootID.tour.id !== tourId)
                    return

                if (!owned && rootID.purchaseSucceeded)
                    return

                rootID.isOwned = owned
                rootID.ownershipChecked = true
                if (owned)
                    rootID.purchasePending = false
            }
        }

        Label {
            Layout.fillWidth: true

            visible: rootID.purchasePending && !rootID.isOwned
            text: qsTr("Purchase pending approval.")
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }

        GridLayout {
            id: purchaseActionsID

            columns: width < 320 ? 1 : 2

            Layout.fillWidth: true
            visible: !GuiController.IsDebug() && !rootID.isOwned
            enabled: !PurchaseController.purchaseInProgress

            StyledButton {
                // PurchaseController tracks this click with the new attempt ID.
                id: unlockTourButtonID

                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: Math.max(50, contentItem.implicitHeight + 12)
                verticalPadding: 6

                enabled: !rootID.purchasePending
                text: qsTr("Unlock tour")
                contentItem: Item {
                    implicitWidth: unlockTourLabelID.implicitWidth
                    implicitHeight: Math.max(unlockTourLabelID.implicitHeight, unlockTourBusyID.implicitHeight)

                    Text {
                        id: unlockTourLabelID

                        anchors.fill: parent
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        wrapMode: Text.Wrap
                        text: unlockTourButtonID.text
                        font {
                            pixelSize: 16
                            bold: true
                        }
                        color: "white"
                        visible: !PurchaseController.purchaseInProgress
                    }

                    StyledBusyIndicator {
                        id: unlockTourBusyID

                        anchors.centerIn: parent
                        implicitHeight: 28
                        width: 28
                        height: 28
                        visible: PurchaseController.purchaseInProgress
                        running: visible
                    }
                }
                onClicked: {
                    rootID.unlockTapped = true
                    PurchaseController.RequestTourPurchaseFlow(rootID.tour)
                }
            }

            StyledButton {
                id: restorePurchaseButtonID
                analyticsId: "tour_restore_purchase"
                analyticsProperties: rootID.viewProperties

                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: Math.max(50, contentItem.implicitHeight + 12)
                verticalPadding: 6

                text: qsTr("Restore purchase")
                reversedColors: true
                contentItem: Text {
                    text: restorePurchaseButtonID.text
                    font: unlockTourLabelID.font
                    color: restorePurchaseButtonID.enabled ? "white" : Colors.disabledBtnText
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.Wrap
                }

                onClicked: PurchaseController.RestoreTourPurchase(rootID.tour)
            }
        }
    }

    Component.onCompleted: {
        Analytics.Track("view_opened", rootID.viewProperties)
        if (rootID.generated)
            return
        rootID.purchasePending = PurchaseController.IsTourPurchasePending(rootID.tour.id)
        PurchaseController.CheckTourOwned(rootID.tour)
    }
}

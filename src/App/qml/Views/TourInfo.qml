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

    property bool isOwned: tour.purchaseInfo.paid !== true
    property bool purchasePending: PurchaseController.IsTourPurchasePending(tour.id)
    property bool purchaseSucceeded: false

    readonly property var tourProperties: PurchaseController.TourAnalyticsProperties(tour)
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

    title: qsTr("Tour Info")

    Connections {
        target: GuiController

        function onOnboardingReset() {
            tourInfoOnboardingID.currentIndex = 0
            tourInfoOnboardingID.active = !GuiController.IsOnboardingStepCompleted(tourInfoOnboardingID.completionKey)
        }
    }

    OnboardingOverlay {
        id: tourInfoOnboardingID

        anchors.fill: parent
        z: 1000

        completionKey: "TourInfoIntro"
        active: !GuiController.IsOnboardingStepCompleted(completionKey)
        topped: currentIndex === 1 || currentIndex === 2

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

        FramedImage {
            id: tourInfoImageID

            Layout.preferredHeight: 300
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignHCenter

            source: rootID.tour.imageUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            visible: status === Image.Ready
        }

        StyledBusyIndicator {
            Layout.preferredWidth: 80
            Layout.preferredHeight: 80
            Layout.alignment: Qt.AlignHCenter

            visible: tourInfoImageID.status !== Image.Ready
        }

        Label {
            Layout.alignment: Qt.AlignHCenter

            text: rootID.tour.title
            font.bold: true
            font.pixelSize: 20
        }

        Label {
            Layout.fillWidth: true

            text: rootID.tour.description
            wrapMode: Text.WordWrap
        }

        TourInfoPanel {
            id: tourInfoPanelID

            Layout.fillWidth: true
            Layout.preferredHeight: 100

            mode: GuiController.TourInfoMode.Info

            stopCount: rootID.tour.stopCount
            distance: rootID.tour.distance
        }

        StyledButton {
            analyticsId: "tour_start"
            analyticsProperties: rootID.viewProperties
            id: startTourButtonID

            Layout.fillWidth: true
            Layout.preferredHeight: 50

            text: qsTr("Start tour")
            visible: !purchaseActionsID.visible
            onClicked: {
                if (!TourController.IsTourValid(rootID.tour))
                    return

                TourController.currentTour = rootID.tour
                mainWindowID.toMainPage()
                GuiController.ChangeMapMode(GuiController.MapMode.DisplayTour)
            }
        }

        Connections {
            target: PurchaseController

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

        RowLayout {
            id: purchaseActionsID

            Layout.fillWidth: true
            visible: !GuiController.IsDebug() && !rootID.isOwned
            enabled: !PurchaseController.purchaseInProgress

            StyledButton {
                // PurchaseController tracks this click with the new attempt ID.
                id: unlockTourButtonID

                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 50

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
                Layout.preferredHeight: 50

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
        rootID.purchasePending = PurchaseController.IsTourPurchasePending(rootID.tour.id)
        PurchaseController.CheckTourOwned(rootID.tour)
    }
}

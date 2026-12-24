import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtLocation
import QtPositioning
import QtQuick.Shapes
import QtQuick.Window

import Analytics
import Colors
import GuiController
import PurchaseController
import TourController

import "Dialogs"
import "GuiItems"
import "Helpers"
import "Views"


ApplicationWindow {
    id: mainWindowID

    property alias mapAnimationHelper: mapAnimationHelperID
    property bool isMobile: Qt.platform.os === "android" || Qt.platform.os === "ios"
    property var editingDraftId: null
    property bool changelogPromptPending: false
    property bool tipsPromptPending: false
    property bool locationDisclosurePending: false

    width: isMobile ? Screen.width : 1080 / 3
    height: isMobile ? Screen.height : 1920 / 3
    flags: isMobile
        ? Qt.Window | Qt.ExpandedClientAreaHint
        : Qt.Window
    visibility: Window.AutomaticVisibility
    visible: true
    color: Colors.bg
    title: "Past Viewer"

    onClosing: (close) => {
        if (Qt.platform.os === "android" && handleSystemBack())
            close.accepted = false
    }

    BorderImage {
        parent: stackViewID.currentItem
        readonly property int marginsValue: -13
        anchors {
            fill: parent
            leftMargin: marginsValue
            rightMargin: marginsValue
            topMargin: marginsValue
            bottomMargin: marginsValue
        }
        z: -0.5
        source: "resources/rough-paper-frame.png"
        border {
            left: 56
            right: 56
            top: 56
            bottom: 56
        }
        horizontalTileMode: BorderImage.Repeat
        verticalTileMode: BorderImage.Repeat
        smooth: true
        opacity: stackViewID.currentItem === stackViewID.initialItem ? 0.0 : 0.40
    }

    PrivacyPolicyDialog {
        id: privacyPolicyID
        parent: Overlay.overlay
        anchors.centerIn: parent
    }

    AnalyticsConsentDialog {
        id: analyticsConsentID
        anchors.centerIn: Overlay.overlay
        onClosed: {
            if (mainWindowID.locationDisclosurePending) {
                mainWindowID.locationDisclosurePending = false
                locationDisclosureID.open()
            } else if (mainWindowID.hasPendingPrompt()) {
                mainWindowID.schedulePromptCheck()
            }
        }
    }

    PromptDialog {
        id: locationDisclosureID
        anchors.centerIn: parent
        closePolicy: Popup.NoAutoClose
        onClosed: {
            if (mainWindowID.hasPendingPrompt())
                mainWindowID.schedulePromptCheck()
        }
        contentItem: ColumnLayout {
            spacing: 16
            Text {
                Layout.fillWidth: true
                text: qsTranslate("MainWindow", "Location access")
                color: Colors.text
                font.pixelSize: 18
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Colors.text
                text: qsTranslate("MainWindow", "PastViewer uses your location to show your position on the map and notify you when you are near historical photos, even when the app is closed or not in use. Nearby photo searches use the map area around your location to retrieve photos.")
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                BaseButton {
                    analyticsId: "location_not_now"
                    analyticsProperties: ({ view: "location_disclosure" })
                    text: qsTranslate("MainWindow", "Not now")
                    onClicked: {
                        locationDisclosureID.close()
                        GuiController.RespondToLocationDisclosure(false)
                    }
                }
                BaseButton {
                    analyticsId: "location_continue"
                    analyticsProperties: ({ view: "location_disclosure" })
                    text: qsTranslate("MainWindow", "Continue")
                    onClicked: {
                        locationDisclosureID.close()
                        GuiController.RespondToLocationDisclosure(true)
                    }
                }
            }
        }
    }

    function openPrivacyPolicy() {
        privacyPolicyID.open()
    }

    function toMainPage() {
        while (stackViewID.depth != 1) {
            stackViewID.pop()
        }
    }

    function openInspectPhotos(photo) {
        stackViewID.push("Views/InspectPhoto.qml", { imageSource: photo })
    }

    function openPhotoDetails(photo, thumbnail, title, year) {
        stackViewID.push("Views/PhotoDetails.qml", {
            imageSource: photo,
            thumbnailSource: thumbnail,
            title: title,
            year: year
        })
    }

    function openSettings() {
        stackViewID.push("Views/Settings.qml")
    }

    function showMap() {
        if (stackViewID.depth > 1)
            stackViewID.pop(null, StackView.Immediate)
    }

    function openTours() {
        stackViewID.push("Views/Tours.qml")
    }

    function openAvailableTours() {
        stackViewID.push("Views/AvailableTours.qml")
    }

    function openGenerateTour() {
        stackViewID.push("Views/GenerateTour.qml", { mapCenter: mapPageInstance.map.center })
    }

    function openTourStopInfo(tourStop) {
        stackViewID.push("Views/TourStopInfo.qml", { tourStop: tourStop })
    }

    function openCreateTour() {
        stackViewID.push("Views/CreateTourChoice.qml")
    }

    function openTourDescription(placeOnMap) {
        stackViewID.push("Views/TourDescription.qml", { placeOnMap: placeOnMap })
    }

    function openDraftEditor(id) {
        const record = TourController.GetDraft(id)
        if (record.id !== undefined)
            stackViewID.push("Views/DraftTourEdit.qml", { record: record })
    }

    function openEditDraftMap(id) {
        if (!TourController.SelectDraft(id))
            return
        editingDraftId = id
        GuiController.ChangeMapMode(GuiController.MapMode.PlaceTour)
        showMap()
        if (TourController.tourPath.length > 0)
            mapPageInstance.map.center = TourController.tourPath[0]
    }

    function openDraftStopEditor(id) {
        const record = TourController.GetDraftStop(id)
        if (record.id !== undefined)
            stackViewID.push("Views/DraftTourEdit.qml", { record: record, editingStop: true })
    }

    function openPlaceTourPath() {
        editingDraftId = null
        GuiController.ChangeMapMode(GuiController.MapMode.PlaceTour)
        showMap()
    }

    function finishPlacedTour() {
        GuiController.ChangeMapMode(GuiController.MapMode.Main)
        showMap()
        const returnDraftId = editingDraftId
        editingDraftId = null
        if (returnDraftId !== null) {
            stackViewID.push("Views/DraftTours.qml", StackView.Immediate)
            openDraftEditor(returnDraftId)
        } else {
            openDrafts()
        }
    }

    function openAddTourStopDescription(coordinate) {
        if (coordinate === undefined)
            stackViewID.push("Views/AddTourStopDescription.qml")
        else
            stackViewID.push("Views/AddTourStopDescription.qml", { stopCoordinate: coordinate, placedStop: true })
    }

    function openDrafts() {
        stackViewID.push("Views/DraftTours.qml")
    }

    function openTourInfoView(tour) {
        stackViewID.push("Views/TourInfo.qml", { tour: tour })
    }

    function hasPendingPrompt() {
        return changelogPromptPending || tipsPromptPending
    }

    function schedulePromptCheck() {
        promptDelayID.restart()
    }

    function scheduleChangelogPrompt() {
        changelogPromptPending = true
        schedulePromptCheck()
    }

    function scheduleTipsPrompt() {
        tipsPromptPending = true
        schedulePromptCheck()
    }

    function tryOpenPendingPrompt() {
        if (!hasPendingPrompt() || stackViewID.busy)
            return

        const currentItem = stackViewID.currentItem
        if (false
                || !currentItem
                || Qt.application.state !== Qt.ApplicationActive
                || errorDialogID.visible
                || analyticsConsentID.visible
                || locationDisclosureID.visible
                || tipsPromptDialogID.visible
                || tipJarDialogID.visible
                || changelogPromptDialogID.visible)
            return

        if (changelogPromptPending) {
            changelogPromptPending = false
            if (GuiController.ShouldShowChangelog())
                changelogPromptDialogID.open()
            else if (tipsPromptPending)
                schedulePromptCheck()
            return
        }

        tipsPromptPending = false
        if (false
                || currentItem.objectName === "cameraModePage"
                || currentItem["blocksTipsPrompt"] === true
                || !GuiController.ShouldShowTipsPrompt())
            return

        tipsPromptDialogID.openPrompt()
    }


    MapAnimationHelper {
        id: mapAnimationHelperID

        map: stackViewID.currentItem ? stackViewID.currentItem.map : null
    }

    StackView {
        id: stackViewID

        anchors.fill: parent
        focus: true

        Keys.onBackPressed: (event) => {
            if (Qt.platform.os === "android")
                event.accepted = mainWindowID.handleSystemBack()
        }

        initialItem: MapPage {
            id: mapPageInstance
        }

        onBusyChanged: {
            if (!busy && mainWindowID.hasPendingPrompt())
                mainWindowID.schedulePromptCheck()
        }
    }

    // Handle both Qt Back key events and older Android close requests.
    function handleSystemBack() {
        if (stackViewID.depth <= 1)
            return false
        if (!stackViewID.busy)
            stackViewID.pop()
        return true
    }

    // Keep the stack unchanged until the interactive back transition completes.
    BackGestureHandler {
        id: backGestureAreaID

        anchors {
            left: parent.left
            top: parent.top
            bottom: parent.bottom
        }
        stackView: stackViewID
        enabled: true
            && Qt.platform.os === "ios"
            && stackView.depth > 1
            && !stackView.busy
    }

    // Prevent page controls from activating while a swipe is settling.
    MouseArea {
        anchors.fill: parent
        z: 1
        enabled: backGestureAreaID.tracking
    }

    Timer {
        id: promptDelayID

        interval: 350
        repeat: false
        onTriggered: mainWindowID.tryOpenPendingPrompt()
    }

    ErrorMessageDialog {
        id: errorDialogID

        anchors.centerIn: Overlay.overlay

        onClosed: {
            if (mainWindowID.hasPendingPrompt())
                mainWindowID.schedulePromptCheck()
        }
    }

    ChangelogPromptDialog {
        id: changelogPromptDialogID

        anchors.centerIn: Overlay.overlay
        version: GuiController.GetAppVersion()

        onOpened: GuiController.MarkChangelogShown()
        onClosed: {
            if (mainWindowID.hasPendingPrompt())
                mainWindowID.schedulePromptCheck()
        }
    }

    TipsPromptDialog {
        id: tipsPromptDialogID

        anchors.centerIn: Overlay.overlay

        onAccepted: {
            PurchaseController.RequestTipFlow()
            if (mainWindowID.hasPendingPrompt())
                mainWindowID.schedulePromptCheck()
        }
        onDiscarded: {
            GuiController.DismissTipsPrompt()
            if (mainWindowID.hasPendingPrompt())
                mainWindowID.schedulePromptCheck()
        }
    }

    TipJarDialog {
        id: tipJarDialogID

        anchors.centerIn: Overlay.overlay

        onClosed: {
            if (mainWindowID.hasPendingPrompt())
                mainWindowID.schedulePromptCheck()
        }
    }

    Connections {
        target: GuiController

        function onLocationDisclosureRequested() {
            if (analyticsConsentID.visible)
                mainWindowID.locationDisclosurePending = true
            else
                locationDisclosureID.open()
        }

        function onShowErrorDialog(message) {
            errorDialogID.errorMessage = message
            errorDialogID.open()
        }

        function onTipsPromptRequested() {
            mainWindowID.scheduleTipsPrompt()
        }
    }

    Connections {
        target: PurchaseController

        function onShowErrorDialog(message) {
            errorDialogID.errorMessage = message
            errorDialogID.open()
        }

        function onTipJarRequested() {
            tipJarDialogID.open()
        }
    }

    Connections {
        target: Qt.application

        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationActive
                    && mainWindowID.hasPendingPrompt())
                mainWindowID.schedulePromptCheck()
        }
    }

    Component.onCompleted: {
        Qt.styleHints.colorScheme = Qt.ColorScheme.Light
        if (Analytics.analyticsAvailable && !Analytics.consentDecided)
            analyticsConsentID.open()
        if (GuiController.ShouldShowChangelog())
            mainWindowID.scheduleChangelogPrompt()
    }

}

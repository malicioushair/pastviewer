import I18nController 1.0
import PastVuModelController 1.0
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Colors
import "../GuiItems"
import "Helpers"

import Analytics
import GuiController
import DiagnosticsController
import "../Dialogs"
import PurchaseController

BasePage {
    Component.onCompleted: Analytics.Track("view_opened", { view: "settings" })

    id: rootID

    title: qsTr("Settings")

    footer: Footer {
        text: qsTr("Version: ") + GuiController.GetAppVersion()
        TapHandler {
            property int adminCounter: 0
            onTapped: {
                if (++adminCounter > 15) {
                    GuiController.isAdmin = !GuiController.isAdmin
                    adminCounter = 0
                }
            }
        }
    }

    PromptDialog {
        id: confirmLogsID
        anchors.centerIn: parent
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAccepted: DiagnosticsController.ShareLogs()

        contentItem: Text {
            wrapMode: Text.WordWrap
            color: Colors.text
            text: qsTr("Create a ZIP with up to seven days of logs, device and app details, and location permission status? Logs may contain personal information. Only share the file with someone you trust.")
        }
    }

    ErrorMessageDialog {
        id: logsErrorID
        anchors.centerIn: parent
        errorMessage: qsTr("Could not prepare or share diagnostic logs. Please try again later.")
    }

    Connections {
        target: DiagnosticsController
        function onFailed() { logsErrorID.open() }
    }

    ScrollView {
        id: settingsScrollViewID

        anchors {
            fill: parent
            margins: 20
        }
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            width: settingsScrollViewID.availableWidth
            spacing: 20

            SettingWithHint {
                helpAnalyticsId: "settings_analytics_help"
                visible: Analytics.analyticsAvailable
                Layout.leftMargin: -7
                description: qsTr("Share usage information and device details with PostHog to help improve PastViewer.")
                StyledCheckBox {
                    text: qsTr("Allow analytics")
                    checked: Analytics.consentGranted
                    onClicked: Analytics.consentGranted = checked
                }
            }

            ColumnLayout {
                id: i18nBlockID

                Layout.rightMargin: 13
                Layout.fillWidth: true
                spacing: 5

                Label {
                    text: qsTr("Language")
                    color: Colors.text
                    font {
                        bold: true
                        pixelSize: 14
                    }
                }

                LanguageComboBox {
                    id: languageComboBoxID

                    Layout.fillWidth: true
                    onActivated: I18nController.SetCurrentLanguage(languageComboBoxID.currentValue);
                }
            }

            SettingWithHint {
                helpAnalyticsId: "settings_nearest_objects_help"
                Layout.leftMargin: -7

                description: qsTr("When enabled, the map shows only historical photos near your current location.")

                StyledCheckBox {
                    checked: PastVuModelController.nearestObjectsOnly
                    text: qsTr("Show only nearest objects")
                    onClicked: PastVuModelController.ToggleOnlyNearestObjects();
                }
            }

            SettingWithHint {
                helpAnalyticsId: "settings_history_near_you_help"
                Layout.leftMargin: -7

                description: qsTr('When enabled, the History near you row lists all photos in the map area within the timeline. When disabled, only nearby photos are shown.')

                StyledCheckBox {
                    checked: PastVuModelController.historyNearModelType
                    text: qsTr('Show all objects in "History near you"')
                    onClicked: PastVuModelController.ToggleHistoryNearYouModel();
                }
            }

            SettingWithHint {
                helpAnalyticsId: "settings_proximity_notifications_help"
                Layout.leftMargin: -7

                description: qsTr("When enabled, PastViewer notifies you when you walk near a historical photo.")

                StyledCheckBox {
                    checked: PastVuModelController.proximityNotificationsEnabled
                    text: qsTr("Proximity notifications")
                    onClicked: PastVuModelController.ToggleProximityNotifications();
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.rightMargin: 18
                spacing: 8
                enabled: PastVuModelController.proximityNotificationsEnabled
                opacity: enabled ? 1.0 : 0.45

                Text {
                    text: qsTr("Notification distance: %1 m").arg(proximityDistanceSliderID.value)
                    color: Colors.text
                    font.family: "monospace"
                }

                Slider {
                    id: proximityDistanceSliderID

                    Layout.fillWidth: true

                    from: PastVuModelController.GetNotificationDistanceMin()
                    to: PastVuModelController.GetNotificationDistanceMax()
                    stepSize: 5
                    snapMode: Slider.SnapAlways
                    value: PastVuModelController.proximityNotificationDistance
                    onMoved: PastVuModelController.proximityNotificationDistance = Math.round(value)

                    background: StyledSliderTrack {
                        control: proximityDistanceSliderID
                        fillTo: proximityDistanceSliderID.visualPosition
                    }

                    handle: StyledSliderHandle {
                        control: proximityDistanceSliderID
                        pressed: proximityDistanceSliderID.pressed
                        visualPosition: proximityDistanceSliderID.visualPosition
                    }
                }
            }

            StyledRangeSlider {
                id: timelineSettingID

                Layout.rightMargin: 18

                rangeMin: PastVuModelController.timelineRange.min
                rangeMax: PastVuModelController.timelineRange.max
                selectedMin: PastVuModelController.userSelectedTimelineRange.min
                selectedMax: PastVuModelController.userSelectedTimelineRange.max

                onSelectedMinChanged: PastVuModelController.userSelectedTimelineRange.min = selectedMin
                onSelectedMaxChanged: PastVuModelController.userSelectedTimelineRange.max = selectedMax
            }

                        ColumnLayout {
                Layout.fillWidth: true
                Layout.rightMargin: 18
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: cacheSliderID.previewMB === 0 ? qsTr("App cache disabled")
                        : qsTr("App cache limit: %1 MB").arg(cacheSliderID.previewMB)
                    color: Colors.text
                    wrapMode: Text.WordWrap
                }

                Slider {
                    id: cacheSliderID

                    readonly property int previewMB: Math.round(valueAt(position))
                    Layout.fillWidth: true
                    from: 0
                    to: GuiController.maxCacheSizeMB
                    stepSize: GuiController.cacheSizeStepMB
                    snapMode: Slider.SnapAlways
                    live: false
                    value: GuiController.cacheSizeMB
                    onValueChanged: GuiController.cacheSizeMB = Math.round(value)

                    background: StyledSliderTrack {
                        control: cacheSliderID
                        fillTo: cacheSliderID.visualPosition
                    }

                    handle: StyledSliderHandle {
                        control: cacheSliderID
                        pressed: cacheSliderID.pressed
                        visualPosition: cacheSliderID.visualPosition
                    }
                }
            }

            SettingWithHint {
                helpAnalyticsId: "settings_support_help"
                visible: PurchaseController.HasTipSupport()
                description: qsTr("By leaving a tip, you support PastViewer's continued development and keep it FREE")

                StyledButton {
                    analyticsId: "settings_support"
                    id: supportButtonID

                    text: qsTr("Support us 💰")
                    onClicked: PurchaseController.RequestTipFlow()
                }
            }

            SettingWithHint {
                helpAnalyticsId: "settings_reset_onboarding_help"
                description: qsTr("Show the introductory tips on the map and photo screens again.")

                StyledButton {
                    analyticsId: "settings_reset_onboarding"
                    id: resetOnboardingID

                    text: qsTr("Reset onboarding")
                    onClicked: GuiController.ResetOnboarding()
                }
            }

            SettingWithHint {
                helpAnalyticsId: "settings_reload_map_help"
                description: qsTr("Load historical photos again for the current map view using your current filters.")

                StyledButton {
                    analyticsId: "settings_reload_map"
                    id: reloadButtonID

                    text: qsTr("Reload map items")
                    onClicked: PastVuModelController.ReloadItems()
                }
            }

            SettingWithHint {
                helpAnalyticsId: "settings_tours_help"
                description: qsTr("Browse and create tours")
                visible: GuiController.isAdmin && PastVuModelController.hasPositionSource

                StyledButton {
                    analyticsId: "settings_tours"
                    id: toursID

                    text: qsTr("Tours")
                    onClicked: mainWindowID.openTours()
                }
            }

            StyledButton {
                analyticsId: "settings_share_logs"
                text: DiagnosticsController.busy ? qsTr("Preparing logs…") : qsTr("Share diagnostic logs")
                enabled: !DiagnosticsController.busy
                onClicked: confirmLogsID.open()
            }

            Text {
                textFormat: Text.StyledText
                linkColor: Colors.accent
                text: '<a href="#">' + qsTr("Privacy policy") + '</a>'
                onLinkActivated: mainWindowID.openPrivacyPolicy()
            }
        }
    }
}

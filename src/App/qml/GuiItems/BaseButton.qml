import QtQuick.Controls

import Analytics

Button {
    id: controlID

    property string analyticsId: ""
    property var analyticsProperties: ({})

    onClicked: {
        if (controlID.analyticsId !== "")
            Analytics.TrackButton(controlID.analyticsId, controlID.analyticsProperties)
    }
}

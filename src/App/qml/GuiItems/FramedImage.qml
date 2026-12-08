import QtQuick

Image {
    id: rootID

    property bool frameEnabled: true
    property bool frameForContent: false

    Item {
        id: frameID

        readonly property real imageScale: 0.2
        readonly property int sourceBorder: 50
        readonly property real visibleWidth: rootID.frameForContent ? rootID.width
                                           : rootID.fillMode === Image.PreserveAspectCrop
                                             ? Math.min(rootID.width, rootID.paintedWidth)
                                             : rootID.paintedWidth
        readonly property real visibleHeight: rootID.frameForContent ? rootID.height
                                            : rootID.fillMode === Image.PreserveAspectCrop
                                              ? Math.min(rootID.height, rootID.paintedHeight)
                                              : rootID.paintedHeight

        anchors.centerIn: parent
        width: visibleWidth + 10
        height: visibleHeight + 10
        visible: rootID.frameEnabled && (rootID.frameForContent || rootID.status === Image.Ready)
        z: -1

        BorderImage {
            width: frameID.width / frameID.imageScale
            height: frameID.height / frameID.imageScale
            scale: frameID.imageScale
            transformOrigin: Item.TopLeft
            source: "../resources/aged-photo-frame.png"
            border {
                left: frameID.sourceBorder
                right: frameID.sourceBorder
                top: frameID.sourceBorder
                bottom: frameID.sourceBorder
            }
            horizontalTileMode: BorderImage.Repeat
            verticalTileMode: BorderImage.Repeat
            smooth: true
        }
    }

    PhotoCorners {
        anchors.fill: frameID
        visible: frameID.visible
        z: 1
    }
}

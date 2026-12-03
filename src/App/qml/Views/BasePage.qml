import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import Colors

import "Helpers"

Page {
    id: rootID

    property bool blocksTipsPrompt: false
    readonly property string postcardSerifFamily: serifFontID.status === FontLoader.Ready ? serifFontID.name : "serif"

    FontLoader {
        id: logoFontID
        source: "../resources/fonts/GreatVibes-Regular.ttf"
    }

    FontLoader {
        id: serifFontID
        source: "../resources/fonts/Lora-Regular.ttf"
    }

    FontLoader {
        id: serifItalicFontID
        source: "../resources/fonts/Lora-Italic.ttf"
    }


    function goBack() {
        if (rootID.StackView.view.depth > 1) {
            rootID.StackView.view.pop()
        }
    }

    header: Header {
        postcardStyle: true
        controlsHidden: "controlsHidden" in rootID && rootID.controlsHidden
        logoFontFamily: logoFontID.status === FontLoader.Ready ? logoFontID.name : "serif"
        titleFontFamily: serifItalicFontID.status === FontLoader.Ready
                            ? serifItalicFontID.name
                            : rootID.postcardSerifFamily
        onBackRequested: rootID.goBack()
    }

    background: Rectangle {
        gradient: Gradient {
            GradientStop { position: 0; color: Colors.postcardPaper }
            GradientStop { position: 1; color: Colors.postcardPaperDark }
        }

        Image {
            anchors.fill: parent
            source: "../resources/old-paper.png"
            fillMode: Image.PreserveAspectCrop
            opacity: 0.15
            smooth: true
        }
    }

    Keys.onBackPressed: (event) => {
        // Android Back is handled by the window close handler. Leave Back
        // events available to the platform when the stack is at its root.
        event.accepted = true
                && Qt.platform.os !== "android"
                && rootID.StackView.view.depth > 1
        if (event.accepted)
            goBack()
    }
}

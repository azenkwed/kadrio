import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtMultimedia

Rectangle {
    id: stage
    color: controller.hasVideo ? "black" : "transparent"

    required property PlayerController controller
    required property Action openFilesAction
    required property Action playDemoAction
    required property Action toggleAction
    required property Action fullscreenAction
    required property Action skipAction
    required property real progress
    required property bool showTitle
    required property real overlayHeight
    readonly property bool hasItem: controller.currentIndex >= 0
    property bool sharpen: false
    property bool bypassSharpen: false
    readonly property bool canSharpen: !softwareRendering && controller.hasVideo
        && video.sourceRect.width > 0 && video.sourceRect.height > 0
        && video.contentRect.width > 0 && video.contentRect.height > 0
        && !!controller.fileDetails.tracks?.some(t => t.video && t.selected && !t.hdr)
    readonly property bool enhancing: sharpen && canSharpen && !bypassSharpen
    onSharpenChanged: bypassSharpen = false
    Connections {
        target: stage.controller
        function onCurrentIndexChanged() {
            stage.bypassSharpen = false
            stage.aspectMode = 0
            stage.resetZoom()
        }
    }
    FrameAnimation {
        property real slowSeconds: 0
        running: stage.enhancing && stage.controller.playing && !stage.controller.seeking
        onRunningChanged: slowSeconds = 0
        onTriggered: {
            slowSeconds = frameTime > 0.055 ? slowSeconds + Math.min(frameTime, 0.1) : 0
            if (slowSeconds > 1.5) stage.bypassSharpen = true
        }
    }
    readonly property bool softwareRendering: GraphicsInfo.api === GraphicsInfo.Software
    Binding {
        stage.controller.videoSink: stage.softwareRendering ? software.videoSink : video.videoSink
        stage.controller.nativeVideo: !stage.softwareRendering
    }

    clip: true
    Landscape {
        anchors.fill: parent
        visible: !stage.controller.hasVideo
        progress: stage.progress
    }
    readonly property size frameSize: controller.videoSink ? controller.videoSink.videoSize : Qt.size(0, 0)
    readonly property real fit: frameSize.width > 0 && frameSize.height > 0
                                ? Math.min(width / frameSize.width, height / frameSize.height) : 0
    readonly property real fittedWidth: frameSize.width * fit
    readonly property real fittedHeight: frameSize.height * fit
    // Original, 16:9, 4:3, Fill (crop), Stretch.
    property int aspectMode: 0
    readonly property real ratio: aspectMode === 1 ? 16 / 9 : aspectMode === 2 ? 4 / 3
                                  : fittedWidth / Math.max(1, fittedHeight)
    readonly property real displayWidth: aspectMode === 0 ? fittedWidth : aspectMode === 4 ? width
        : aspectMode === 3 ? Math.max(width, height * ratio) : Math.min(width, height * ratio)
    readonly property real displayHeight: aspectMode === 0 ? fittedHeight : aspectMode === 4 ? height
        : displayWidth / Math.max(0.001, ratio)
    onAspectModeChanged: resetZoom()
    property real zoom: 1
    function resetZoom() {
        zoom = 1
        picture.horizontal = 0
        picture.vertical = 0
    }
    onZoomChanged: if (zoom === 1) resetZoom()
    Item {
        id: picture
        objectName: "videoPicture"
        width: stage.width
        height: stage.height
        scale: stage.zoom
        transform: Scale {
            origin.x: picture.width / 2
            origin.y: picture.height / 2
            xScale: stage.fittedWidth > 0 ? stage.displayWidth / stage.fittedWidth : 1
            yScale: stage.fittedHeight > 0 ? stage.displayHeight / stage.fittedHeight : 1
        }
        // Store fractions of the available travel so resizing cannot expose an edge.
        property real horizontal: 0
        property real vertical: 0
        readonly property real limitX: Math.max(0, (stage.displayWidth * scale - width) / 2)
        readonly property real limitY: Math.max(0, (stage.displayHeight * scale - height) / 2)
        x: horizontal * limitX
        y: vertical * limitY
        VideoOutput {
            id: video
            objectName: "videoOutput"
            anchors.fill: parent
            visible: stage.controller.hasVideo && !stage.softwareRendering
            fillMode: VideoOutput.PreserveAspectFit
        }
        ShaderEffectSource {
            id: scaledVideo
            anchors.fill: video
            visible: false
            sourceItem: stage.enhancing ? video : null
            hideSource: stage.enhancing
            smooth: true
        }
        ShaderEffect {
            anchors.fill: video
            visible: stage.enhancing
            property variant source: scaledVideo
            // Sample across the interpolation blur, not just adjacent display pixels.
            readonly property real radius: Math.max(1, Math.min(4,
                0.85 * video.contentRect.width / Math.max(1, video.sourceRect.width)))
            readonly property vector2d stepSize: Qt.vector2d(radius / Math.max(1, width),
                                                             radius / Math.max(1, height))
            fragmentShader: stage.enhancing ? Qt.resolvedUrl("sharpen.frag.qsb") : ""
            onStatusChanged: {
                if (status === ShaderEffect.Error)
                    Qt.callLater(() => { stage.bypassSharpen = true })
            }
        }
        SoftwareVideo {
            id: software
            objectName: "softwareVideo"
            anchors.fill: parent
            visible: stage.controller.hasVideo && stage.softwareRendering
        }
    }
    DragHandler {
        target: null
        enabled: stage.controller.hasVideo && stage.zoom > 1
        cursorShape: active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        onActiveChanged: if (active) videoClick.pending = false
        onTranslationChanged: delta => {
            if (picture.limitX > 0)
                picture.horizontal = Math.max(-1, Math.min(1, picture.horizontal + delta.x / picture.limitX))
            if (picture.limitY > 0)
                picture.vertical = Math.max(-1, Math.min(1, picture.vertical + delta.y / picture.limitY))
        }
    }
    Rectangle {
        width: parent.width
        height: 165
        visible: stage.controller.hasVideo && stage.showTitle
        gradient: Gradient {
            GradientStop { position: 0; color: "#ec000000" }
            GradientStop { position: 1; color: "transparent" }
        }
    }
    TapHandler {
        id: videoClick
        objectName: "videoClickHandler"
        property bool pending: false
        enabled: stage.hasItem
        exclusiveSignals: TapHandler.SingleTap | TapHandler.DoubleTap
        onPressedChanged: if (pressed) pending = true
        onSingleTapped: if (pending) stage.toggleAction.trigger()
        onDoubleTapped: {
            if (!pending)
                return
            if (stage.controller.hasVideo)
                stage.fullscreenAction.trigger()
            else
                stage.toggleAction.trigger()
        }
    }
    Connections {
        target: stage.controller
        // The playlist can advance while Qt waits for a second click.
        function onCurrentIndexChanged() { videoClick.pending = false }
    }
    Rectangle {
        anchors.fill: parent
        visible: !stage.hasItem
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "#ca121426" }
            GradientStop { position: 0.75; color: "transparent" }
        }
    }
    Column {
        anchors.left: parent.left
        anchors.leftMargin: parent.width * 0.075
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width * 0.83
        visible: !stage.hasItem
        spacing: 12

        Label {
            text: Qt.application.name
            font.pixelSize: Math.min(60, stage.width * 0.09)
            font.weight: Font.DemiBold
            font.letterSpacing: -1.6
            color: "white"
        }
        Label {
            width: parent.width
            text: qsTr("Drop a video or audio file here to play it.")
            color: "#efeaf4"
            lineHeight: 1.3
            font.pixelSize: 16
        }
        Row {
            topPadding: 10
            spacing: 12
            Button {
                id: openButton
                action: stage.openFilesAction
                horizontalPadding: 20
                implicitHeight: 42
                palette.buttonText: Theme.colors.onAccent
                font.weight: Font.DemiBold
                background: Rectangle {
                    radius: 8
                    color: openButton.hovered ? Theme.colors.accentHover : Theme.colors.accent
                    border.width: openButton.visualFocus ? 2 : 0
                    border.color: "white"
                }
            }
            Button {
                id: demoButton
                objectName: "demoButton"
                action: stage.playDemoAction
                palette.buttonText: "white"
                horizontalPadding: 20
                implicitHeight: 42
                background: Rectangle {
                    radius: 8
                    color: demoButton.hovered ? "#60485567" : "#40111423"
                    border.width: demoButton.visualFocus ? 2 : 1
                    border.color: demoButton.visualFocus ? "white" : "#8affffff"
                }
            }
        }
    }

    Column {
        anchors { left: parent.left; top: parent.top; margins: 24 }
        width: parent.width - 48
        spacing: 5
        visible: stage.hasItem && stage.showTitle
        Label {
            text: stage.controller.opening ? qsTr("OPENING…")
                  : stage.controller.failed ? qsTr("PLAYBACK FAILED")
                  : stage.controller.playing ? qsTr("NOW PLAYING")
                  : stage.controller.paused ? qsTr("PAUSED")
                  : stage.controller.ended ? qsTr("FINISHED") : qsTr("STOPPED")
            color: "#ffbd9d"
            font.pixelSize: 11
            font.letterSpacing: 1.8
            font.weight: Font.DemiBold
        }
        Label {
            width: parent.width
            text: stage.controller.currentName
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            color: "white"
            font.pixelSize: 22
            font.weight: Font.Medium
        }
        Label {
            width: parent.width
            text: stage.controller.details
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: "#f1eff9"
            font.pixelSize: 14
        }
    }
    Rectangle {
        anchors.fill: parent
        visible: dropZone.containsDrag
        color: "#33121328"
        border.width: 3
        border.color: Theme.colors.accent
    }
    SubtitleLayer {
        objectName: "subtitleLayer"
        source: stage.controller.subtitles
        anchors.centerIn: parent
        width: stage.fittedWidth
        height: stage.fittedHeight
        visible: stage.controller.hasVideo && source.graphical && source.enabled
    }
    Label {
        objectName: "subtitleOverlay"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.max(stage.overlayHeight + 12, stage.height * 0.06)
        width: Math.min(implicitWidth, stage.width * 0.92)
        visible: stage.controller.hasVideo && !stage.controller.subtitles.graphical && text.length > 0
        text: stage.controller.subtitles.text
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        maximumLineCount: 8
        font.pixelSize: Math.max(16, Math.min(stage.height * 0.048, stage.width * 0.045, 54))
                        * stage.controller.subtitles.sizePercent / 100
        font.weight: Font.DemiBold
        color: stage.controller.subtitles.style === 2 ? "#ffe167" : "white"
        style: stage.controller.subtitles.style === 0 ? Text.Normal : Text.Outline
        styleColor: "black"
        padding: 6
        background: Rectangle {
            radius: 5
            color: stage.controller.subtitles.style === 0 ? "#b0000000" : "transparent"
        }
    }
    DropArea {
        id: dropZone
        anchors.fill: parent
        onEntered: drag => drag.accepted = drag.hasUrls
        onDropped: drop => {
            if (drop.urls.length === 1 && stage.controller.loaded && stage.controller.hasVideo
                    && /\.(srt|vtt|ass|sup)$/i.test(drop.urls[0].toString())) {
                stage.controller.dismissError()
                stage.controller.subtitles.openFile(drop.urls[0])
            } else {
                stage.controller.openFiles(drop.urls)
            }
            drop.acceptProposedAction()
        }
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 16 }
        anchors.bottomMargin: stage.overlayHeight + 16
        height: Math.max(48, errorText.implicitHeight + 20)
        radius: 8
        color: Theme.colors.errorBackground
        visible: stage.controller.error.length > 0
        RowLayout {
            anchors { fill: parent; margins: 6; leftMargin: 14 }
            Label {
                id: errorText
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: stage.controller.error
                color: Theme.colors.error
            }
            Button {
                objectName: "retryButton"
                visible: stage.controller.failed
                action: stage.toggleAction
            }
            Button {
                objectName: "skipButton"
                visible: stage.controller.failed && stage.skipAction.enabled
                action: stage.skipAction
                text: qsTr("Skip")
            }
            Button {
                visible: stage.controller.audioUnavailable
                text: qsTr("Play without audio")
                onClicked: stage.controller.playSilently()
            }
            IconButton {
                text: qsTr("Dismiss")
                path: "M6 6L18 18 M6 18L18 6"
                onClicked: stage.controller.dismissError()
            }
        }
    }
}

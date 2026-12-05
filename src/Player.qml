import QtQml 2.12
import QtQuick 2.12
import QtMultimedia 5.12
import CCTV_Viewer.Multimedia 1.0

FocusScope {
    id: root

    property string color: "black"

    property var avOptions: ({})

    property alias loops: qmlAvPlayer.loops
    property alias source: qmlAvPlayer.source
    property alias muted: qmlAvPlayer.muted
    property alias volume: qmlAvPlayer.volume
    readonly property alias hasAudio: qmlAvPlayer.hasAudio

    property int stallTimeout: 5000
    property int firstFrameTimeout: 15000
    property double lastFrameAt: 0
    property int reconnectAttempt: 0
    property bool reconnecting: false
    readonly property bool streamActive: visible
        && qmlAvPlayer.playbackState === MediaPlayer.PlayingState

    function resetWatchdog() {
        lastFrameAt = Date.now();
        reconnectAttempt = 0;
        reconnecting = false;
        retryTimer.stop();
    }

    function restartStalledStream() {
        if (reconnecting || !streamActive) {
            return;
        }

        reconnecting = true;
        ++reconnectAttempt;
        qmlAvPlayer.autoPlay = false;
        qmlAvPlayer.stop();
        message.text = qsTr("Reconnecting...");

        const delay = Math.min(30000, Math.pow(2, Math.min(reconnectAttempt - 1, 5)) * 1000);
        retryTimer.interval = delay;
        retryTimer.start();
        console.log(qsTr("Stream stalled for %1 ms; reconnect attempt %2")
                    .arg(stallTimeout)
                    .arg(reconnectAttempt));
    }

    function checkForStalledStream() {
        if (!streamActive || reconnecting) {
            return;
        }

        const timeout = qmlAvPlayer.hasVideo ? stallTimeout : firstFrameTimeout;
        if (lastFrameAt > 0 && Date.now() - lastFrameAt >= timeout) {
            restartStalledStream();
        }
    }

    onVisibleChanged: {
        if (visible) {
            resetWatchdog();
            if (!timer.running) {
                timer.start();
            }
        } else {
            timer.stop();
            retryTimer.stop();
            reconnecting = false;
            qmlAvPlayer.autoPlay = false;
            qmlAvPlayer.stop();
        }
    }
    onSourceChanged: resetWatchdog()
    onStreamActiveChanged: {
        if (streamActive) {
            resetWatchdog();
        }
    }
    Component.onCompleted: {
        if (visible) {
            resetWatchdog();
            timer.start();
        }
    }

    Connections {
        target: qmlAvPlayer

        function onVideoFramePresented() {
            lastFrameAt = Date.now();
            reconnectAttempt = 0;
            reconnecting = false;
            retryTimer.stop();
        }
    }

    Timer {
        id: frameWatchdog

        interval: 1000
        repeat: true
        running: root.streamActive
        onTriggered: root.checkForStalledStream()
    }

    Timer {
        id: retryTimer

        onTriggered: {
            if (!root.visible) {
                return;
            }
            qmlAvPlayer.autoPlay = true;
            lastFrameAt = Date.now();
            reconnecting = false;
        }
    }

    Timer {
        id: timer

        interval: 50

        onTriggered: {
            if (root.visible) {
                qmlAvPlayer.autoPlay = true;
            }
        }
    }

    Rectangle {
        color: root.color
        border.color: "#101010"
        anchors.fill: parent

        VideoOutput {
            id: videoOutput

            source: qmlAvPlayer
            anchors.fill: parent
        }

//        Rectangle {
//            id: shutter

//            color: root.color
//            visible: qmlAvPlayer.status !== MediaPlayer.Buffering && qmlAvPlayer.status !== MediaPlayer.Buffered
//            anchors.fill: parent
//        }

        Text {
            id: message

            color: "white"
            visible: root.reconnecting || qmlAvPlayer.status !== MediaPlayer.Buffered
            anchors.centerIn: parent
        }

        QmlAVPlayer {
            id: qmlAvPlayer

            autoLoad: false

            avOptions: {
                var avOptions = root.avOptions;

                // BUG: Без этого кода значения по умолчанию не устанавливаются. Это не должно происходить в коде плеера!
                Object.assignDefault(avOptions, layoutCollectionSettings.toJSValue("defaultAVFormatOptions"));

                return avOptions;
            }

            onStatusChanged: {
                switch (status) {
                case MediaPlayer.NoMedia:
                    message.text = qsTr("No media");
                    break;
                case MediaPlayer.Loading:
                    message.text = qsTr("Loading...");
                    break;
                case MediaPlayer.Loaded:
                    message.text = qsTr("Loaded");
                    break;
                case MediaPlayer.Buffering:
                    break;
                case MediaPlayer.Stalled:
                    message.text = qsTr("Stalled");
                    break;
                case MediaPlayer.Buffered:
                    break;
                case MediaPlayer.EndOfMedia:
                    message.text = qsTr("End of media");
                    break;
                case MediaPlayer.InvalidMedia:
                    message.text = qsTr("Error!");
                    break;
                case MediaPlayer.UnknownStatus:
                    break;
                }
            }

            onBufferProgressChanged: {
                message.text = qsTr("Buffering %1\%").arg(Math.round(bufferProgress * 100));
            }
        }
    }

    function play() { qmlAvPlayer.play(); }
//    function pause() { mediaPlayer.pause(); }
//    function seek(position) { mediaPlayer.seek(position); }
    function stop() { qmlAvPlayer.stop(); }
}

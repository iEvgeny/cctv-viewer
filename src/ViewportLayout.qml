import QtQuick 2.12
import QtMultimedia 5.12
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Templates 1.0 as T
import CCTV_Viewer.Models 1.0
import CCTV_Viewer.Utils 1.0

T.ViewportLayout {
    id: root

    property color color: "black"

    aspectRatio: model ? model.aspectRatio : Qt.size(16, 9)

    function toggleMute() {
        if (currentItem && currentItem.hasAudio && model && currentIndex >= 0) {
            const item = model.get(currentIndex);
            item.volume = item.volume > 0 ? 0 : 1;
        }
    }

    Keys.onPressed: (event) => {
        event.accepted = false;
        if (event.modifiers & (Qt.AltModifier | Qt.ControlModifier | Qt.MetaModifier)) {
            return;
        }
        if (event.key === Qt.Key_F || event.text.toUpperCase() === qsTr("F", "Shortcut").toUpperCase()) {
            event.accepted = toggleFullScreen();
        } else if (event.key === Qt.Key_M || event.text.toUpperCase() === qsTr("M", "Shortcut").toUpperCase()) {
            if (currentIndex >= 0) {
                toggleMute();
                event.accepted = true;
            }
        } else if (event.key === Qt.Key_Escape) {
            if (fullScreenIndex >= 0 || currentIndex >= 0) {
                clearSelection();
                event.accepted = true;
            }
        } else if (event.key === Qt.Key_Delete) {
            if (model && selectedIndexes.length > 0) {
                for (let i = 0; i < selectedIndexes.length; ++i) {
                    model.get(selectedIndexes[i]).clear();
                }
                event.accepted = true;
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        z: -1
        color: root.color
    }

    delegate: T.Viewport {
        id: viewport

        readonly property bool hasAudio: player.hasAudio
        readonly property bool fullScreen: T.ViewportLayout.fullScreen
        readonly property bool highlighted: root.multiSelection && T.ViewportLayout.selected
        readonly property real streamBitrate: {
            BitrateMonitor.revision;
            return BitrateMonitor.rateFor(model.url);
        }

        contentZoomEnabled: fullScreen || (root.model ? root.model.size === Qt.size(1, 1) : false)
        activeFocusOnTab: root.fullScreenIndex < 0 || fullScreen

        Player {
            id: player

            parent: viewport.contentItem
            anchors.fill: parent
            color: root.color
            source: model.url
            volume: (viewport.fullScreen && viewportSettings.unmuteWhenFullScreen) ? 1 : model.volume
            avOptions: model.avFormatOptions
            loops: MediaPlayer.Infinite
        }

        Rectangle {
            anchors.fill: parent
            color: viewport.highlighted ? "#4000a8ff" : "transparent"
            border.width: (viewport.activeFocus && !Context.config.kioskMode) ? 1 : 0
            border.color: "#00dd00"
        }

        Rectangle {
            x: viewportSettings.bitrateOverlayCorner % 2 === 0 ? 6 : parent.width - width - 6
            y: viewportSettings.bitrateOverlayCorner < 2 ? 6 : parent.height - height - 6
            width: bitrateText.implicitWidth + 10
            height: bitrateText.implicitHeight + 4
            radius: 3
            color: "#B3000000"
            visible: viewportSettings.showStreamBitrate && model.url.length > 0
            z: 4

            Text {
                id: bitrateText
                anchors.centerIn: parent
                color: viewport.streamBitrate > 0.01 ? "#7CFFB2" : "#C8C8C8"
                font.pointSize: rootWindow.font.pointSize * 0.8
                text: viewport.streamBitrate < 0
                    ? "—"
                    : viewport.streamBitrate.toFixed(2) + " Mbit/s"
            }
        }
    }
}

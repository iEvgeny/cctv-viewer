import QtQuick 2.12
import QtMultimedia 5.12
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Templates 1.0 as T
import CCTV_Viewer.Models 1.0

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
            id: nameBadge

            readonly property int corner: Math.max(0, Math.min(3, model.nameCorner >= 0
                ? model.nameCorner : cameraNameSettings.corner))

            x: corner % 2 === 0 ? 6 : parent.width - width - 6
            y: corner < 2 ? 6 : parent.height - height - 6
            width: Math.max(0, Math.min(nameText.implicitWidth + 12, viewport.width - 12))
            height: nameText.implicitHeight + 4
            radius: 3
            color: "#B3000000"
            visible: cameraNameSettings.showNames && model.showName && model.name.length > 0
                && viewport.width > 24 && viewport.height > 16
            z: 5

            Text {
                id: nameText

                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                anchors.topMargin: 2
                anchors.bottomMargin: 2
                text: model.name
                color: "white"
                font.pointSize: Math.max(6, Math.min(48, cameraNameSettings.fontSize))
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}

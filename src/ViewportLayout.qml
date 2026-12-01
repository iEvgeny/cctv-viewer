import QtQuick 2.12
import QtMultimedia 5.12
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Utils 1.0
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

    delegate: FocusScope {
        id: viewport

        readonly property bool hasAudio: player.hasAudio
        readonly property bool fullScreen: T.ViewportLayout.fullScreen
        readonly property bool zoomEnabled: fullScreen || (root.model && root.model.size.width === 1 && root.model.size.height === 1)
        readonly property bool highlighted: root.multiSelection && T.ViewportLayout.selected

        // The pan is a fraction of the viewport size, so the visible part of the picture
        // survives a resize.
        property real zoomScale: 1
        property real panX: 0
        property real panY: 0

        clip: true
        activeFocusOnTab: root.fullScreenIndex < 0 || fullScreen

        onVisibleChanged: if (!visible) { resetZoom(); }
        onZoomEnabledChanged: if (!zoomEnabled) { resetZoom(); }

        function resetZoom() {
            zoomScale = 1;
            panX = 0;
            panY = 0;
        }

        function zoomAt(x, y, scale) {
            const minScale = 1;
            const maxScale = 10;

            const newScale = scale.clamp(minScale, maxScale);
            const factor = newScale / zoomScale;
            const fractionX = x / width;
            const fractionY = y / height;
            panX = (fractionX - (fractionX - panX) * factor).clamp(1 - newScale, 0);
            panY = (fractionY - (fractionY - panY) * factor).clamp(1 - newScale, 0);
            zoomScale = newScale;
        }

        Player {
            id: player

            width: parent.width
            height: parent.height
            color: root.color
            source: model.url
            volume: (viewport.fullScreen && viewportSettings.unmuteWhenFullScreen) ? 1 : model.volume
            avOptions: model.avFormatOptions
            loops: MediaPlayer.Infinite
            transformOrigin: Item.TopLeft
            scale: viewport.zoomScale
            x: panX * viewport.width
            y: panY * viewport.height

            // Animated apart from the size: a resize moves the picture at once.
            property real panX: viewport.panX
            property real panY: viewport.panY

            Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutQuad } }
            Behavior on panX { NumberAnimation { duration: 100; easing.type: Easing.OutQuad } }
            Behavior on panY { NumberAnimation { duration: 100; easing.type: Easing.OutQuad } }
        }

        Rectangle {
            anchors.fill: parent
            color: viewport.highlighted ? "#4000a8ff" : "transparent"
            border.width: (viewport.activeFocus && !Context.config.kioskMode) ? 1 : 0
            border.color: "#00dd00"
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.NoButton

            onWheel: (wheel) => {
                if (!(wheel.modifiers & Qt.ControlModifier)) {
                    wheel.accepted = false;
                    return;
                }
                if (!viewport.zoomEnabled) {
                    // viewport.fullScreen only mirrors the layout. The request goes to the attached
                    // property; the layout refuses it for a viewport that is alone in the layout.
                    viewport.T.ViewportLayout.fullScreen = true;
                    if (!viewport.fullScreen) {
                        return;
                    }
                    viewport.forceActiveFocus();
                }

                // One notch of a regular mouse wheel is 120 units and changes the scale by 10%.
                const delta = wheel.angleDelta.y / 120;
                const zoomFactor = 1 + delta * 0.1;
                viewport.zoomAt(wheel.x, wheel.y, viewport.zoomScale * zoomFactor);
            }
        }
    }
}

import QtQml 2.12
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

        readonly property bool fullScreen: T.ViewportLayout.fullScreen
        readonly property bool highlighted: root.multiSelection && T.ViewportLayout.selected
        readonly property bool wholeLayout: root.model
            ? model.columnSpan === root.model.size.width && model.rowSpan === root.model.size.height
            : false
        readonly property bool fullQuality: model.altUrl.length > 0
            && (model.alwaysUseAltUrl || (model.useAltUrl && (fullScreen || wholeLayout)))
        readonly property url layoutUrl: (viewportSettings.useLowQualityStreamInLayout
            || model.altUrl.length === 0) ? model.url : model.altUrl
        readonly property bool backgroundStopped: viewportSettings.stopBackgroundStreams
            && root.fullScreenIndex >= 0 && !fullScreen

        // Two streams per viewport: "low" is the stream the layout shows, "full" is
        // the full-quality stream used while expanded. The incoming stream loads
        // underneath the visible one and takes over once it has a picture, so
        // expanding never shows a black tile while the other stream connects.
        property string showingSlot: "low"
        property string pendingSlot: ""
        readonly property bool transitioning: pendingSlot !== ""
        // Set briefly when the full-quality stream could not be opened.
        property real failedAt: -1
        // Keep the layout stream after a failed full-quality swap. Reset when the
        // user edits a URL or turns the full-quality switch back on.
        property bool fullFailed: false

        // No swap when the layout already shows the full-quality URL (the global
        // setting is off) or when the viewport has no alternate URL.
        readonly property string desiredSlot: (fullQuality && !fullFailed
            && layoutUrl.toString() !== model.altUrl.toString()) ? "full" : "low"

        readonly property bool hasAudio: showingSlot === "full" ? fullSlot.hasAudio : lowSlot.hasAudio

        function updateTransition() {
            // A stopped viewport has no players; the swap starts when it resumes.
            if (viewport.backgroundStopped) {
                pendingSlot = "";
                return;
            }
            if (desiredSlot === showingSlot) {
                pendingSlot = "";
                return;
            }
            if (desiredSlot !== pendingSlot) {
                pendingSlot = desiredSlot;
            }
        }

        function commitTransition() {
            if (pendingSlot === "") {
                return;
            }
            showingSlot = pendingSlot;
            pendingSlot = "";
        }

        // Keep the visible stream on screen and stop claiming a full-quality stream
        // that cannot play. The always/whole-layout cases also need the local
        // fullFailed flag: clearing the settings alone cannot make them fall back.
        function abortTransition() {
            if (pendingSlot === "full") {
                pendingSlot = "";
                failedAt = Date.now();
                fullFailed = true;
                model.useAltUrl = false;
                model.alwaysUseAltUrl = false;
                return;
            }
            pendingSlot = "";
        }

        onDesiredSlotChanged: updateTransition()
        onBackgroundStoppedChanged: updateTransition()
        Component.onCompleted: updateTransition()

        Connections {
            target: model

            function onUrlChanged() {
                viewport.fullFailed = false;
                viewport.updateTransition();
            }
            function onAltUrlChanged() {
                viewport.fullFailed = false;
                viewport.updateTransition();
            }
            function onUseAltUrlChanged() {
                if (model.useAltUrl) {
                    viewport.fullFailed = false;
                }
                viewport.updateTransition();
            }
            function onAlwaysUseAltUrlChanged() {
                if (model.alwaysUseAltUrl) {
                    viewport.fullFailed = false;
                }
                viewport.updateTransition();
            }
        }

        // A stream that never yields a frame (unreachable host, stalled demuxer)
        // must not leave the viewport waiting forever.
        Timer {
            interval: 15000
            running: viewport.transitioning
            onTriggered: viewport.abortTransition()
        }

        contentZoomEnabled: fullScreen || wholeLayout
        activeFocusOnTab: root.fullScreenIndex < 0 || fullScreen

        Player {
            id: lowSlot

            parent: viewport.contentItem
            anchors.fill: parent
            color: root.color
            source: viewport.layoutUrl
            playing: viewport.visible && root.visible && !viewport.backgroundStopped
                && (viewport.showingSlot === "low" || viewport.pendingSlot === "low")
            visible: viewport.showingSlot === "low"
            volume: visible
                ? ((viewport.fullScreen && viewportSettings.unmuteWhenFullScreen) ? 1 : model.volume)
                : 0
            avOptions: model.avFormatOptions
            loops: MediaPlayer.Infinite

            onHasVideoChanged: {
                if (hasVideo && viewport.pendingSlot === "low") {
                    viewport.commitTransition();
                }
            }

            onStatusChanged: {
                if ((status === MediaPlayer.InvalidMedia || status === MediaPlayer.NoMedia)
                        && viewport.pendingSlot === "low") {
                    viewport.abortTransition();
                }
            }
        }

        Player {
            id: fullSlot

            parent: viewport.contentItem
            anchors.fill: parent
            color: root.color
            source: model.altUrl
            playing: viewport.visible && root.visible && !viewport.backgroundStopped
                && (viewport.showingSlot === "full" || viewport.pendingSlot === "full")
            visible: viewport.showingSlot === "full"
            volume: visible
                ? ((viewport.fullScreen && viewportSettings.unmuteWhenFullScreen) ? 1 : model.volume)
                : 0
            avOptions: model.avFormatOptions
            loops: MediaPlayer.Infinite

            onHasVideoChanged: {
                if (hasVideo && viewport.pendingSlot === "full") {
                    viewport.commitTransition();
                }
            }

            onStatusChanged: {
                if ((status === MediaPlayer.InvalidMedia || status === MediaPlayer.NoMedia)
                        && viewport.pendingSlot === "full") {
                    viewport.abortTransition();
                }
            }
        }

        // Brief marker when the full-quality stream could not be opened.
        Rectangle {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 8
            width: 12
            height: 12
            radius: 6
            color: "#ff4040"
            visible: viewport.failedAt > 0
            z: 2

            Timer {
                interval: 3000
                running: viewport.failedAt > 0
                onTriggered: viewport.failedAt = -1
            }
        }

        Rectangle {
            anchors.fill: parent
            color: viewport.highlighted ? "#4000a8ff" : "transparent"
            border.width: (viewport.activeFocus && !Context.config.kioskMode) ? 1 : 0
            border.color: "#00dd00"
        }
    }
}

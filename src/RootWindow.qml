import QtQml 2.12
import QtQuick 2.12
import QtQuick.Window 2.12
import QtQuick.Layouts 1.12
import QtQuick.Controls 2.12
import QtQuick.Dialogs 1.3
import Qt.labs.settings 1.0
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Models 1.0
import CCTV_Viewer.Utils 1.0

ApplicationWindow {
    id: rootWindow

    title: qsTr("CCTV Viewer")

    visible: true
    visibility: Context.config.fullScreen ? Window.FullScreen : Window.Windowed
    width: rootWindowSettings.width
    height: rootWindowSettings.height
    // The repeater drops a removed layout before the current index is clamped, so clamp it here
    // as well. Reading the count also re-evaluates the binding when the layouts are created.
    readonly property var currentLayout: layoutRepeater.itemAt(Math.min(stackLayout.currentIndex, layoutRepeater.count - 1))

    // Right-to-left User Interfaces support
    LayoutMirroring.enabled: Qt.application.layoutDirection == Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    Binding {
        target: rootWindowSettings
        property: "width"
        value: rootWindow.width
        when: !Context.config.fullScreen
    }

    Binding {
        target: rootWindowSettings
        property: "height"
        value: rootWindow.height
        when: !Context.config.fullScreen
    }

    Settings {
        id: generalSettings

        fileName: Context.config.fileName
        property bool singleApplication: true
    }

    Settings {
        id: rootWindowSettings

        fileName: Context.config.fileName
        category: "RootWindow"
        property int width: 1280 + 48 // SideBar compact width
        property int height: 720
        property bool fullScreen
        property bool sidebarAutoCollapse: true

        Component.onCompleted: {
            // Do not initialize "fullScreen" if option "-f" is set
            if (!Context.config.fullScreen) {
                Context.config.fullScreen = rootWindowSettings.fullScreen;
            }

            rootWindowSettings.fullScreen = Qt.binding(function() { return Context.config.fullScreen; });
        }
    }

    Settings {
        id: layoutCollectionSettings

        fileName: Context.config.fileName
        // TODO: Rename to "ViewportLayoutCollection" when the config migrates to YAML
        category: "ViewportsLayoutsCollection"

        property int currentIndex
        property string models
        // TODO: Move to "View"
        property bool presetIndicator: true
        // TODO: Move to "Viewport"
        property string defaultAVFormatOptions: JSON.stringify({
            "analyzeduration": 0, // 0 µs
            "probesize": 500000   // 500 KB
        })

        function toJSValue(key) {
            var obj = {};

            try {
                obj = JSON.parse(layoutCollectionSettings[String(key)]);
            } catch(err) {
                Utils.log_error(qsTr("Error reading configuration!"));
            }

            return obj;
        }
    }

    Settings {
        id: viewSettings

        fileName: Context.config.fileName
        category: "View"

        property bool hideCursorWhenFullScreen: true
    }

    Settings {
        id: viewportSettings

        fileName: Context.config.fileName
        category: "Viewport"

        property bool unmuteWhenFullScreen: false
    }

    Settings {
        id: cameraNameSettings

        fileName: Context.config.fileName
        category: "CameraNames"

        property bool showNames: true
        // 0 = top left, 1 = top right, 2 = bottom left, 3 = bottom right
        property int corner: 0
        property int fontSize: 11
    }

    Settings {
        id: presetsSettings

        fileName: Context.config.fileName
        category: "Presets"

        property bool carouselRunning: false
        property int carouselInterval: 15000 // ms
    }

    Settings {
        id: viewportLayoutSettings

        fileName: Context.config.fileName
        category: "ViewportLayout"

        property bool keepCroppedViewports: true
    }

    Shortcut {
        sequence: "Alt+Right"
        onActivated: stackLayout.currentIndex = Math.min(stackLayout.currentIndex + 1, stackLayout.count - 1)
    }
    Shortcut {
        sequence: "Alt+Left"
        onActivated: stackLayout.currentIndex = Math.max(stackLayout.currentIndex - 1, 0)
    }
    // Shortcuts for the first 9 presets (Alt + 1, Alt + 2, ..., Alt + 9)
    Repeater {
        model: Context.config.kioskMode ? 0 : Math.min(stackLayout.count, 9)

        Item {
            Shortcut {
                sequence: "Alt+" + (index + 1)
                onActivated: stackLayout.currentIndex = index
            }
        }
    }
    Shortcut {
        sequence: "Space"
        enabled: presetsSettings.carouselRunning
        onActivated: carouselTimer.paused = !carouselTimer.paused
    }
    Shortcut {
        sequences: ["F11", StandardKey.FullScreen]
        onActivated: toggleFullScreen()
        onActivatedAmbiguously: toggleFullScreen()

        function toggleFullScreen() {
            Context.config.fullScreen = !Context.config.fullScreen;
        }
    }
    Shortcut {
        sequence: StandardKey.Quit
        onActivated: Qt.quit()
    }

    ViewportLayoutCollectionModel {
        id: layoutCollectionModel

        property bool loaded: false

        // Demo group
        ViewportLayoutModel { size: Qt.size(2, 2) }
        ViewportLayoutModel { size: Qt.size(3, 3) }
        ViewportLayoutModel { size: Qt.size(1, 1) }

        onCountChanged: {
            if (loaded) {
                stackLayout.currentIndex = stackLayout.currentIndex.clamp(0, count - 1);
            }
        }
        Component.onCompleted: {
            const requested = Context.config.currentIndex >= 0 ? Context.config.currentIndex : layoutCollectionSettings.currentIndex;
            const saved = layoutCollectionSettings.models;
            changed.connect(function () {
                layoutCollectionSettings.models = JSON.stringify(toJSValue());
            });
            if (!saved.trim().length) {
                const demo = get(0);
                demo.get(0).url = "rtmp://live.a71.ru/demo/0";
                demo.get(1).url = "rtmp://live.a71.ru/demo/1";
            } else {
                try {
                    fromJSValue(JSON.parse(saved));
                } catch (err) {
                    Utils.log_error(qsTr("Error reading configuration!"));
                }
            }
            if (count === 0) {
                append().size = Qt.size(3, 3);
            }

            stackLayout.currentIndex = requested.clamp(0, count - 1);
            loaded = true;
            layoutCollectionSettings.currentIndex = stackLayout.currentIndex;
        }
    }

    Item {
        height: parent.height
        anchors.left: parent.left
        anchors.right: sideBarLoader.left

        StackLayout {
            id: stackLayout

            visible: false
            currentIndex: -1
            anchors.fill: parent

            onCurrentIndexChanged: {
                if (layoutCollectionModel.loaded) {
                    layoutCollectionSettings.currentIndex = currentIndex;
                }
                if (carouselTimer.running) {
                    carouselTimer.restart();
                }
            }

            Repeater {
                id: layoutRepeater
                model: layoutCollectionModel

                ViewportLayout {
                    model: layoutModel
                    focus: true
                }
            }

            Timer {
                id: carouselTimer

                repeat: true
                interval: presetsSettings.carouselInterval
                running: presetsSettings.carouselRunning && !paused

                property bool paused: false

                onTriggered: {
                    // Scrolling carousel to right
                    if (stackLayout.currentIndex < layoutCollectionModel.count - 1) {
                        ++stackLayout.currentIndex
                    } else {
                        stackLayout.currentIndex = 0;
                    }
                }
            }
        }

        PresetIndicator {
            visible: layoutCollectionSettings.presetIndicator && stackLayout.count > 1
            count: stackLayout.count
            currentIndex: stackLayout.currentIndex
            carouselState: {
                if (!presetsSettings.carouselRunning) {
                    return PresetIndicator.Disabled;
                }
                return carouselTimer.paused ? PresetIndicator.Paused : PresetIndicator.Running;
            }
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter

            onCurrentIndexChanged: stackLayout.currentIndex = currentIndex
            onCarouselControlClicked: carouselTimer.paused = (carouselState === PresetIndicator.Running)
        }
    }


    Loader {
        id: sideBarLoader

        height: parent.height
        anchors.right: parent.right

        Component.onCompleted: {
            if (!Context.config.kioskMode) {
                source = "SideBar.qml";
            }
        }
    }

    MessageDialog {
        title: qsTr("Already running!")
        icon: StandardIcon.Warning
        text: qsTr("The application is already running!")
        informativeText: qsTr("Go to the first instance and allow multiple instances of the app to run in Settings.")
        standardButtons: MessageDialog.Ok

        onVisibilityChanged: !visible && Qt.quit();
        Component.onCompleted: {
            if (generalSettings.singleApplication && SingleApplication.isRunning()) {
                open();
            } else {
                stackLayout.visible = true;
            }
        }
    }

    SettingsDialog {
        id: settingsDialog
    }

    CursorShape {
        id: cursorShape

        autoHide: rootWindow.activeFocusItem != null && // Disabled when ApplicationWindow is't active
                  !settingsDialog.visible &&
                  (sideBarLoader.status === Loader.Null || sideBarLoader.item.state === SideBar.Compact) &&
                  Context.config.fullScreen && viewSettings.hideCursorWhenFullScreen
        autoHideTimeout: 3000
        anchors.fill: parent
    }
}

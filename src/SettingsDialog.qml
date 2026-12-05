import QtQuick 2.12
import QtQuick.Layouts 1.12
import QtQuick.Controls 2.12
import QtQuick.Dialogs 1.3
import CCTV_Viewer.Utils 1.0

Dialog {
    title: qsTr("Settings")
    modality: Qt.ApplicationModal
    standardButtons: StandardButton.Ok | StandardButton.Cancel

    onVisibleChanged: {
        if (visible) {
            loadSettings();
        }
    }
    onAccepted: saveSettings()

    ColumnLayout {
        anchors.fill: parent

        GroupBox {
            title: qsTr("General")

            Layout.fillWidth: true

            ColumnLayout {

                width: parent.width

                CheckBox {
                    id: singleApplicationCheckBox

                    text: qsTr("Allow running multiple application instances")
                }

                CheckBox {
                    id: sidebarAutoCollapseCheckBox

                    text: qsTr("Automatically collapse sidebar") 
                }

                RowLayout {
                    Layout.fillWidth: true

                    Button {
                        text: qsTr("Export settings...")
                        Layout.fillWidth: true

                        onClicked: exportWarningDialog.open()
                    }

                    Button {
                        text: qsTr("Import settings...")
                        Layout.fillWidth: true

                        onClicked: importFileDialog.open()
                    }
                }
            }
        }

        GroupBox {
            title: qsTr("View")

            Layout.fillWidth: true

            ColumnLayout {
                width: parent.width

                CheckBox {
                    id: presetIndicatorCheckBox

                    text: qsTr("Show preset indicator")
                }

                CheckBox {
                    id: hideCursorWhenFullScreenCheckBox

                    text: qsTr("Hide cursor in full screen mode")
                }
            }
        }

        GroupBox {
            title: qsTr("Viewport")

            Layout.fillWidth: true

            ColumnLayout {
                width: parent.width

                CheckBox {
                    id: unmuteWhenFullScreenCheckBox

                    text: qsTr("Unmute when the viewport is in full screen mode")
                }

                Label {
                    text: qsTr("Default FFmpeg options")
                }

                TextField {
                    id: defaultAVFormatOptions

                    selectByMouse: true

                    Layout.fillWidth: true
                }
            }
        }

        GroupBox {
            title: qsTr("Viewport layout")

            Layout.fillWidth: true

            ColumnLayout {
                width: parent.width

                CheckBox {
                    id: keepCroppedViewportsCheckBox

                    text: qsTr("Keep viewports outside the layout when it shrinks") + Utils.THIN_SPACE + "*"

                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: qsTr("Hidden viewports are restored when the layout is expanded again.\nThey are kept until the application is closed.")
                }
            }
        }

        GroupBox {
            title: qsTr("Presets")

            Layout.fillWidth: true

            ColumnLayout {
                width: parent.width

                RowLayout  {
                    width: parent.width

                    CheckBox {
                        id: carouselRunningCheckBox

                        text: qsTr("Run presets carousel with interval (sec.):")

                        Layout.fillWidth: true
                    }

                    SpinBox {
                        id: carouselIntervalSpinBox

                        property int valueFactor: 1000

                        enabled: carouselRunningCheckBox.checked

                        stepSize: 100
                        from: stepSize
                        to: 300 * stepSize
                        editable: true

                        validator: DoubleValidator {
                            decimals: 2
                            bottom: Math.min(carouselIntervalSpinBox.from, carouselIntervalSpinBox.to)
                            top:  Math.max(carouselIntervalSpinBox.from, carouselIntervalSpinBox.to)
                        }
                        textFromValue: function(value, locale) {
                            return Number(value / valueFactor).toLocaleString(locale, 'f', validator.decimals)
                        }
                        valueFromText: function(text, locale) {
                            return Number.fromLocaleString(locale, text) * valueFactor
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: exportSettingsDialog

        title: qsTr("Export settings")
        selectExisting: false
        defaultSuffix: "json"
        folder: shortcuts.home
        nameFilters: [
            qsTr("CCTV Viewer settings (*.json)"),
            qsTr("All files (*)")
        ]

        onAccepted: {
            saveSettings();
            if (!Context.config.exportSettings(fileUrl)) {
                settingsErrorDialog.text = Context.config.lastError();
                settingsErrorDialog.open();
            }
        }
    }

    MessageDialog {
        id: exportWarningDialog

        title: qsTr("Export settings")
        icon: StandardIcon.Warning
        text: qsTr("The settings file will contain camera URLs and passwords in plain text.")
        informativeText: qsTr("Store it securely and do not share it with untrusted people.")
        standardButtons: MessageDialog.Ok | MessageDialog.Cancel

        onAccepted: exportSettingsDialog.open()
    }

    FileDialog {
        id: importFileDialog

        title: qsTr("Import settings")
        selectExisting: true
        folder: shortcuts.home
        nameFilters: [
            qsTr("CCTV Viewer settings (*.json)"),
            qsTr("All files (*)")
        ]

        onAccepted: importConfirmationDialog.open()
    }

    MessageDialog {
        id: importConfirmationDialog

        title: qsTr("Import settings")
        icon: StandardIcon.Warning
        text: qsTr("Replace all current settings and presets?")
        informativeText: qsTr("The current configuration will be backed up. The imported settings are applied after the application restarts.")
        standardButtons: MessageDialog.Ok | MessageDialog.Cancel

        onAccepted: {
            if (!Context.config.queueImportSettings(importFileDialog.fileUrl)) {
                settingsErrorDialog.text = Context.config.lastError();
                settingsErrorDialog.open();
                return;
            }
            restartDialog.open();
        }
    }

    MessageDialog {
        id: restartDialog

        title: qsTr("Settings imported")
        text: qsTr("Restart CCTV Viewer to apply the imported settings.")
        informativeText: qsTr("Quit now?")
        standardButtons: MessageDialog.Ok | MessageDialog.Cancel

        onAccepted: Qt.quit()
    }

    MessageDialog {
        id: settingsErrorDialog

        title: qsTr("Settings")
        icon: StandardIcon.Critical
        standardButtons: MessageDialog.Ok
    }

    function loadSettings() {
        singleApplicationCheckBox.checked = !generalSettings.singleApplication;
        
        sidebarAutoCollapseCheckBox.checked = rootWindowSettings.sidebarAutoCollapse;
        
        presetIndicatorCheckBox.checked = layoutCollectionSettings.presetIndicator;

        hideCursorWhenFullScreenCheckBox.checked = viewSettings.hideCursorWhenFullScreen;

        unmuteWhenFullScreenCheckBox.checked = viewportSettings.unmuteWhenFullScreen;

        keepCroppedViewportsCheckBox.checked = viewportLayoutSettings.keepCroppedViewports;

        carouselRunningCheckBox.checked = presetsSettings.carouselRunning;
        carouselIntervalSpinBox.value = presetsSettings.carouselInterval;

        defaultAVFormatOptions.text = "";
        var options = layoutCollectionSettings.toJSValue("defaultAVFormatOptions");
        for (var key in options) {
            if (typeof options[key] === "string" || typeof options[key] === "number") {
                defaultAVFormatOptions.text += "-%1 %2 ".arg(key).arg(options[key]);
            }
        }
        defaultAVFormatOptions.text = defaultAVFormatOptions.text.trim();
    }

    function saveSettings() {
        generalSettings.singleApplication = !singleApplicationCheckBox.checked;
        
        rootWindowSettings.sidebarAutoCollapse = sidebarAutoCollapseCheckBox.checked;
        
        layoutCollectionSettings.presetIndicator = presetIndicatorCheckBox.checked;

        viewSettings.hideCursorWhenFullScreen = hideCursorWhenFullScreenCheckBox.checked;

        viewportSettings.unmuteWhenFullScreen = unmuteWhenFullScreenCheckBox.checked;

        viewportLayoutSettings.keepCroppedViewports = keepCroppedViewportsCheckBox.checked;

        presetsSettings.carouselRunning = carouselRunningCheckBox.checked;
        presetsSettings.carouselInterval = carouselIntervalSpinBox.value;

        layoutCollectionSettings.defaultAVFormatOptions = JSON.stringify(Utils.parseOptions(defaultAVFormatOptions.text));
    }
}

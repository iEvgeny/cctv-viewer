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

                Button {
                    text: qsTr("Extract all camera logins and passwords")
                    Layout.fillWidth: true

                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Move credentials from all camera URLs into the per-camera fields")

                    onClicked: extractAllCredentialsDialog.open()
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

    MessageDialog {
        id: extractAllCredentialsDialog

        title: qsTr("Camera credentials")
        icon: StandardIcon.Warning
        text: qsTr("Extract login and password from all camera URLs?")
        informativeText: qsTr("All presets will be modified. Viewports with different credentials in their URLs are skipped.")
        standardButtons: MessageDialog.Ok | MessageDialog.Cancel

        onAccepted: {
            const result = extractAllCredentials();
            if (result.extracted === 0 && result.skipped === 0) {
                extractAllCredentialsResult.text = qsTr("No login or password found in camera URLs.");
            } else {
                extractAllCredentialsResult.text = qsTr("Extracted from %1 viewport(s); skipped %2.")
                    .arg(result.extracted)
                    .arg(result.skipped);
            }
            extractAllCredentialsResult.open();
        }
    }

    MessageDialog {
        id: extractAllCredentialsResult

        title: qsTr("Camera credentials")
        standardButtons: MessageDialog.Ok
    }

    function extractAllCredentials() {
        let extracted = 0;
        let skipped = 0;

        for (let presetIndex = 0; presetIndex < layoutCollectionModel.count; ++presetIndex) {
            const preset = layoutCollectionModel.get(presetIndex);
            const count = preset.size.width * preset.size.height;
            for (let index = 0; index < count; ++index) {
                const item = preset.get(index);
                const urls = [
                    {
                        value: item.url,
                        set: function(value) { item.url = value; }
                    }
                ];
                const found = [];
                for (let i = 0; i < urls.length; ++i) {
                    const info = item.splitCredentials(urls[i].value);
                    if (info.found) {
                        found.push({ info: info, set: urls[i].set });
                    }
                }
                if (found.length === 0) {
                    continue;
                }

                const first = found[0].info;
                let different = false;
                for (let i = 1; i < found.length; ++i) {
                    if (found[i].info.username !== first.username
                            || found[i].info.password !== first.password) {
                        different = true;
                        break;
                    }
                }
                if (different) {
                    ++skipped;
                    continue;
                }

                item.username = first.username;
                item.password = first.password;
                for (let i = 0; i < found.length; ++i) {
                    found[i].set(found[i].info.url);
                }
                ++extracted;
            }
        }

        return { extracted: extracted, skipped: skipped };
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

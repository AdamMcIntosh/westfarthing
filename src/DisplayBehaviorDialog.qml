import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

WfDialog {
    id: dialog
    objectName: "displayBehaviorDialog"
    title: qsTr("Display behavior")
    readonly property var backend: monitorProfiles.behavior
    readonly property bool testing: backend.seconds > 0
    readonly property var selected: backend.displays[display.currentIndex] || ({})
    width: Math.min(590, parent ? parent.width - 40 : 590)

    function loadSelection() {
        mode.currentIndex = selected.mode ?? (selected.mirrored ? 1 : 0)
        position.currentIndex = selected.position ?? 0
        lid.currentIndex = selected.lid ?? 0
    }
    function refresh() {
        backend.scan()
        display.currentIndex = backend.displays.length ? 0 : -1
        unknown.currentIndex = backend.fallback
        loadSelection()
    }
    onOpened: refresh()
    onClosed: if (testing) backend.finish(false)

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            WfComboBox {
                id: display
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                enabled: !dialog.testing
                model: dialog.backend.displays
                textRole: "description"
                onActivated: dialog.loadSelection()
            }
            WfButton {
                iconName: "refresh"
                tooltipText: qsTr("Refresh")
                enabled: !dialog.testing
                onClicked: dialog.refresh()
            }
        }
        GridLayout {
            columns: 2
            columnSpacing: 20
            rowSpacing: 10
            Layout.fillWidth: true
            enabled: !dialog.testing && display.currentIndex >= 0
            Label { text: qsTr("Lid open") }
            WfComboBox {
                id: mode
                Layout.fillWidth: true
                model: [qsTr("Extend"), qsTr("Mirror"), qsTr("External only")]
            }
            Label { text: qsTr("Position") }
            WfComboBox {
                id: position
                Layout.fillWidth: true
                enabled: mode.currentIndex === 0
                model: [qsTr("Right"), qsTr("Left"), qsTr("Above"), qsTr("Below")]
            }
            Label { text: qsTr("Lid closed") }
            WfComboBox {
                id: lid
                Layout.fillWidth: true
                enabled: remember.checked
                model: [qsTr("System default"), qsTr("External only"), qsTr("Suspend")]
            }
            Label { text: qsTr("Unknown displays") }
            WfComboBox {
                id: unknown
                Layout.fillWidth: true
                enabled: remember.checked
                model: [qsTr("Keep existing rules"), qsTr("Mirror"), qsTr("Extend")]
            }
        }
        CheckBox {
            id: remember
            checked: true
            enabled: !dialog.testing
            text: qsTr("Remember this display on reconnect")
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Test uses the preferred resolution at 100% scale. Lid and fallback rules apply only after saving.")
        }
        Label {
            Layout.fillWidth: true
            visible: mode.currentIndex === 1 || unknown.currentIndex === 1 || !!dialog.selected.mirrored
            wrapMode: Text.Wrap
            color: theme.accent
            text: qsTr("Closing the lid disables the mirror source. Saved mirrors switch to independent displays in clamshell mode.")
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            visible: text.length > 0
            textFormat: Text.PlainText
            text: dialog.testing ? qsTr("Reverting in %1 s").arg(dialog.backend.seconds) : dialog.backend.status
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            WfButton {
                text: dialog.testing ? qsTr("Revert") : qsTr("Close")
                onClicked: dialog.testing ? dialog.backend.finish(false) : dialog.close()
            }
            WfButton {
                primary: true
                enabled: display.currentIndex >= 0 && dialog.backend.seconds !== 20
                text: dialog.testing ? qsTr("Keep layout") : qsTr("Test layout")
                onClicked: {
                    if (dialog.testing)
                        dialog.backend.finish(true)
                    else
                        dialog.backend.test(display.currentIndex, mode.currentIndex, position.currentIndex,
                                            lid.currentIndex, unknown.currentIndex, remember.checked)
                }
            }
        }
    }
}

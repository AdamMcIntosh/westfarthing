import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1080
    height: 780
    minimumWidth: 820
    minimumHeight: 600
    visible: true
    title: qsTr("Cuttlefish — Monitor Profiles")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.enabled: rtl
    LayoutMirroring.childrenInherit: true

    onClosing: function(close) {
        if (monitorProfiles.behavior.seconds > 0) monitorProfiles.behavior.finish(false)
        if (monitorProfiles.busy)
            close.accepted = false
        else if (monitorProfiles.dirty && !discardClose) {
            close.accepted = false
            closeDialog.open()
        }
    }

    DisplayBehaviorDialog { id: behaviorDialog }

    property bool discardClose: false
    property string pendingProfile: ""

    function refresh() {
        if (monitorProfiles.dirty)
            refreshDialog.open()
        else
            monitorProfiles.refresh()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        WfTopBar {
            iconName: "monitor"
            title: qsTr("Cuttlefish")

            WfComboBox {
                id: profiles
                Layout.preferredWidth: 180
                model: monitorProfiles.profiles
                textRole: "name"
                valueRole: "file"
                enabled: !monitorProfiles.busy
            }

            WfButton {
                compact: true
                text: qsTr("Load draft")
                enabled: !monitorProfiles.busy && !monitorProfiles.stale && profiles.currentIndex >= 0
                onClicked: {
                    win.pendingProfile = profiles.currentValue
                    if (monitorProfiles.dirty)
                        loadDialog.open()
                    else
                        monitorProfiles.loadProfile(win.pendingProfile)
                }
            }

            WfTextField {
                id: profileName
                Layout.preferredWidth: 180
                implicitHeight: 32
                placeholderText: qsTr("New profile name")
                maximumLength: 80
                enabled: !monitorProfiles.busy
            }

            WfButton {
                iconName: "save"
                compact: true
                text: qsTr("Save draft")
                enabled: !monitorProfiles.busy && !monitorProfiles.stale && profileName.text.trim().length > 0
                onClicked: monitorProfiles.saveProfile(profileName.text)
            }

            Item { Layout.fillWidth: true }

            WfButton {
                iconName: "refresh"
                subtle: true
                compact: true
                tooltipText: qsTr("Refresh")
                shortcutHint: "Ctrl+R"
                enabled: !monitorProfiles.busy
                onClicked: win.refresh()
            }

            WfButton {
                iconName: "help"
                subtle: true
                compact: true
                tooltipText: qsTr("Keyboard shortcuts")
                shortcutHint: "F1"
                onClicked: help.opened ? help.close() : help.open()
            }
        }

        WfButton {
            objectName: "displayBehaviorButton"
            Layout.leftMargin: 14
            Layout.topMargin: 6
            iconName: "monitor"
            text: qsTr("Display behavior")
            enabled: !monitorProfiles.busy
            onClicked: behaviorDialog.open()
        }

        // Linked brightness & stale notice strip.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: linkRow.implicitHeight + 16
            color: theme.background

            RowLayout {
                id: linkRow
                anchors.fill: parent
                anchors.margins: 8
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 10

                Label {
                    text: qsTr("Linked brightness (%)")
                    textFormat: Text.PlainText
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: theme.foreground
                }

                WfSpinBox {
                    id: linked
                    from: 0
                    to: 100
                    value: 50
                    enabled: !monitorProfiles.busy && !monitorProfiles.stale
                }

                WfButton {
                    compact: true
                    text: qsTr("Set all drafts")
                    enabled: linked.enabled
                    onClicked: monitorProfiles.linkBrightness(linked.value)
                }

                Label {
                    visible: monitorProfiles.stale
                    Layout.fillWidth: true
                    text: qsTr("Refresh required before editing or applying. Profiles never apply automatically on login or reconnect.")
                    textFormat: Text.PlainText
                    font.pixelSize: 12
                    color: theme.colors.yellow || "#e0af68"
                    elide: Text.ElideRight
                }

                Item { Layout.fillWidth: true; visible: !monitorProfiles.stale }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.08)
            }
        }

        WfStageBackdrop {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ScrollView {
                id: monScroll
                anchors.fill: parent
                anchors.margins: 16
                clip: true
                contentWidth: availableWidth
                visible: monitorProfiles.monitors.length > 0

                ColumnLayout {
                    width: monScroll.availableWidth
                    spacing: 12

                    Repeater {
                        model: monitorProfiles.monitors
                        delegate: WfCard {
                            id: monitorCard
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true
                            implicitHeight: cardCol.implicitHeight + 28
                            color: theme.background

                            ColumnLayout {
                                id: cardCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    WfIcon {
                                        name: "monitor"
                                        size: 16
                                        color: theme.accent
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: monitorCard.modelData.connector + " · " + monitorCard.modelData.name
                                        textFormat: Text.PlainText
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        color: theme.foreground
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    visible: monitorCard.modelData.features.length === 0
                                    text: qsTr("No supported DDC controls were readable. Built-in panels may not support DDC/CI; check the monitor menu and device permissions.")
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                    color: theme.foreground
                                    opacity: 0.65
                                    wrapMode: Text.Wrap
                                }

                                Repeater {
                                    model: monitorCard.modelData.features
                                    delegate: RowLayout {
                                        id: controlRow
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: 12

                                        Label {
                                            Layout.preferredWidth: 160
                                            text: controlRow.modelData.code === "10"
                                                ? qsTr("Brightness")
                                                : (controlRow.modelData.code === "12" ? qsTr("Contrast") : qsTr("Monitor volume"))
                                            textFormat: Text.PlainText
                                            font.pixelSize: 13
                                            color: theme.foreground
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: qsTr("Current %1 · maximum %2")
                                                .arg(controlRow.modelData.current)
                                                .arg(controlRow.modelData.maximum)
                                            textFormat: Text.PlainText
                                            font.pixelSize: 12
                                            color: theme.foreground
                                            opacity: 0.62
                                        }

                                        WfSpinBox {
                                            objectName: "monitorValue"
                                            from: 0
                                            to: controlRow.modelData.maximum
                                            value: controlRow.modelData.target
                                            enabled: !monitorProfiles.busy && !monitorProfiles.stale
                                            onValueModified: monitorProfiles.setTarget(monitorCard.index, controlRow.modelData.code, value)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Item {
                anchors.fill: parent
                visible: monitorProfiles.monitors.length === 0 && !monitorProfiles.busy

                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(460, parent.width - 48)
                    spacing: 12

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        radius: Math.min(6, theme.radius)
                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.14)
                        border.width: 1
                        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.32)

                        WfIcon {
                            anchors.centerIn: parent
                            name: "monitor"
                            size: 22
                            color: theme.accent
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("No monitors loaded. Refresh to discover DDC displays.")
                        textFormat: Text.PlainText
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: theme.foreground
                        wrapMode: Text.Wrap
                    }

                    WfButton {
                        Layout.alignment: Qt.AlignHCenter
                        iconName: "refresh"
                        primary: true
                        text: qsTr("Refresh")
                        onClicked: win.refresh()
                    }
                }
            }
        }

        WfStatusBar {
            statusText: monitorProfiles.busy ? qsTr("Working…") : (monitorProfiles.dirty ? qsTr("Review changes") : qsTr("Ready"))
            statusTone: monitorProfiles.dirty ? "warning" : (monitorProfiles.monitors.length > 0 ? "active" : "idle")
            message: monitorProfiles.message

            WfButton {
                visible: monitorProfiles.busy
                iconName: "stop"
                compact: true
                danger: true
                text: qsTr("Cancel operation")
                onClicked: monitorProfiles.cancel()
            }

            WfButton {
                objectName: "monitorReview"
                iconName: "check"
                compact: true
                primary: true
                text: qsTr("Review changes")
                shortcutHint: "Ctrl+Enter"
                enabled: monitorProfiles.dirty && !monitorProfiles.busy && !monitorProfiles.stale
                onClicked: {
                    if (monitorProfiles.preview())
                        reviewDialog.open()
                }
            }
        }
    }

    WfDialog {
        id: reviewDialog
        objectName: "monitorReviewDialog"
        title: qsTr("Apply monitor changes?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: ColumnLayout {
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: qsTr("Controls are applied one at a time. If a monitor disconnects or rejects a value, earlier changes may remain. Refresh before loading the previous-values profile.")
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: theme.foreground
                opacity: 0.72
                wrapMode: Text.Wrap
            }

            WfCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 220
                recessed: true

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    contentWidth: availableWidth

                    TextArea {
                        text: monitorProfiles.review
                        readOnly: true
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        color: theme.foreground
                        font.pixelSize: 12
                        background: null
                    }
                }
            }
        }
        onAccepted: monitorProfiles.apply()
        Component.onCompleted: {
            footer.LayoutMirroring.enabled = win.rtl
            footer.LayoutMirroring.childrenInherit = true
        }
    }

    WfDialog {
        id: refreshDialog
        title: qsTr("Discard draft and refresh?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: monitorProfiles.refresh()
        Component.onCompleted: {
            footer.LayoutMirroring.enabled = win.rtl
            footer.LayoutMirroring.childrenInherit = true
        }
    }

    WfDialog {
        id: loadDialog
        title: qsTr("Replace draft with profile values?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: monitorProfiles.loadProfile(win.pendingProfile)
        Component.onCompleted: {
            footer.LayoutMirroring.enabled = win.rtl
            footer.LayoutMirroring.childrenInherit = true
        }
    }

    WfDialog {
        id: closeDialog
        title: qsTr("Close and discard draft changes?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: {
            win.discardClose = true
            win.close()
        }
        Component.onCompleted: {
            footer.LayoutMirroring.enabled = win.rtl
            footer.LayoutMirroring.childrenInherit = true
        }
    }

    WfHelpOverlay {
        id: help
        objectName: "monitorHelp"
        rtl: win.rtl
        heading: qsTr("Cuttlefish shortcuts")
        summary: qsTr("Inspect and stage DDC/CI brightness, contrast, and monitor volume controls via ddcutil, link brightness across displays, and review changes before applying.")
        shortcuts: [
            { keys: "Ctrl+R", action: qsTr("Refresh") },
            { keys: "Ctrl+Enter", action: qsTr("Review changes") },
            { keys: "F1 / Ctrl+?", action: qsTr("Show or hide keyboard shortcuts") },
            { keys: "Ctrl+W / Ctrl+Q", action: qsTr("Close") }
        ]
    }

    Shortcut { sequence: "Ctrl+R"; enabled: !monitorProfiles.busy; onActivated: win.refresh() }
    Shortcut { sequence: "Ctrl+Return"; enabled: !monitorProfiles.busy; onActivated: { if (monitorProfiles.preview()) reviewDialog.open() } }
    Shortcut { sequences: ["Ctrl+W", "Ctrl+Q"]; onActivated: win.close() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Component.onCompleted: monitorProfiles.refresh()
}

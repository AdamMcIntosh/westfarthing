import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1120
    height: 800
    minimumWidth: 880
    minimumHeight: 660
    visible: true
    title: qsTr("Bowerbird — Desktop Settings")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    property int tabIndex: 0
    property bool restoring: false
    property bool discardClose: false
    property string pendingTheme: ""
    property string pendingProfile: ""
    property string exportName: ""
    property bool choosingWowFolder: false
    property bool allowClose: false
    property int pendingTabSync: -1

    function syncActiveTab() {
        if (desktopSettings.busy) {
            pendingTabSync = tabIndex
            return
        }
        pendingTabSync = -1
        if (tabIndex === 4)
            desktopSettings.refreshProfiles()
        else if (tabIndex === 3)
            desktopSettings.refreshApps()
        else if (tabIndex > 0 && !desktopSettings.settingsReady)
            desktopSettings.refreshSettings()
    }

    onTabIndexChanged: syncActiveTab()
    onVisibleChanged: if (visible) allowClose = false

    Component.onCompleted: desktopSettings.reload()
    onClosing: function(event) {
        if (desktopSettings.busy)
            event.accepted = false
        else if (desktopSettings.dirty && !allowClose) {
            event.accepted = false
            discardClose = true
            discard.open()
        }
    }

    function previewColor(key, fallback) {
        const value = desktopSettings.palette[key]
        return /^#[0-9a-fA-F]{6}$/.test(value || "") ? value : fallback
    }
    function loadTheme(name) {
        if (desktopSettings.dirty) {
            pendingProfile = ""
            pendingTheme = name
            discardClose = false
            discard.open()
        } else {
            desktopSettings.loadTheme(name)
        }
    }
    function loadProfile(name) {
        if (desktopSettings.dirty) {
            pendingProfile = name
            discardClose = false
            discard.open()
        } else {
            desktopSettings.loadProfile(name)
        }
    }
    function review(restore) {
        restoring = restore
        if (restore)
            desktopSettings.previewRestore()
        else
            desktopSettings.previewApply()
    }
    function isRolePinned(role) {
        const defs = (desktopSettings.preservation && desktopSettings.preservation.protectedDefaults) || {}
        return defs[role] !== undefined
    }
    function isPkgPinned(pkgName) {
        if (!pkgName || pkgName.length === 0)
            return false
        const p = desktopSettings.preservation || {}
        const pkgs = p.protectedPackages || []
        for (let i = 0; i < pkgs.length; i++)
            if (pkgs[i].name === pkgName)
                return true
        const defs = p.protectedDefaults || {}
        for (const k in defs)
            if (defs[k].package && defs[k].package.source === "repo" && defs[k].package.name === pkgName)
                return true
        return false
    }

    Connections { target: settingsImportPicker; function onSelected(urls) { if (urls.length > 0) desktopSettings.importProfile(urls[0]) } }
    Connections { target: settingsExportPicker; function onSelected(urls) { if (urls.length > 0) { if (win.choosingWowFolder) desktopSettings.wowFolder = urls[0]; else desktopSettings.exportProfile(win.exportName, urls[0]); } } }
    Connections {
        target: desktopSettings
        function onChanged() {
            if (!desktopSettings.busy && win.pendingTabSync >= 0)
                win.syncActiveTab()
            if (!desktopSettings.busy && desktopSettings.fileReviewReady && !fileConfirmation.visible) fileConfirmation.open()
            if (desktopSettings.review.length > 0 && !confirmation.visible)
                confirmation.open()
        }
    }

    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+S"; enabled: !desktopSettings.busy; onActivated: naming.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+N"; enabled: !desktopSettings.busy; onActivated: { if (win.tabIndex === 3) newLauncher.open(); else if (win.tabIndex === 4) { profileNaming.duplicate = false; profileNaming.open() } else naming.open() } }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+1"; onActivated: win.tabIndex = 0 }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.tabIndex = 1 }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.tabIndex = 2 }
    Shortcut { sequence: "Ctrl+4"; onActivated: win.tabIndex = 3 }
    Shortcut { sequence: "Ctrl+5"; onActivated: win.tabIndex = 4 }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            WfTopBar {
                iconName: "sliders"
                title: qsTr("Bowerbird")

                Item { Layout.fillWidth: true }

                WfToolGroup {
                    WfButton { compact: true; subtle: true; text: qsTr("Theme"); selected: win.tabIndex === 0; shortcutHint: "Ctrl+1"; onClicked: win.tabIndex = 0 }
                    WfButton { compact: true; subtle: true; text: qsTr("Desktop"); selected: win.tabIndex === 1; shortcutHint: "Ctrl+2"; onClicked: win.tabIndex = 1 }
                    WfButton { compact: true; subtle: true; text: qsTr("Default apps"); selected: win.tabIndex === 2; shortcutHint: "Ctrl+3"; onClicked: win.tabIndex = 2 }
                    WfButton { compact: true; subtle: true; text: qsTr("Applications"); selected: win.tabIndex === 3; shortcutHint: "Ctrl+4"; onClicked: win.tabIndex = 3 }
                    WfButton { compact: true; subtle: true; text: qsTr("Profiles"); selected: win.tabIndex === 4; shortcutHint: "Ctrl+5"; onClicked: win.tabIndex = 4 }
                }

                Item { Layout.fillWidth: true }

                WfButton {
                    iconName: "help"
                    subtle: true
                    compact: true
                    tooltipText: qsTr("Keyboard shortcuts")
                    shortcutHint: "F1"
                    onClicked: help.opened ? help.close() : help.open()
                }
            }

            Rectangle {
                objectName: "preservationAttentionBanner"
                visible: desktopSettings.hasPreservationAttention
                Layout.fillWidth: true
                implicitHeight: bannerRow.implicitHeight + 16
                color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, theme.light ? 0.12 : 0.18)

                RowLayout {
                    id: bannerRow
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 8
                    anchors.bottomMargin: 8
                    spacing: 10

                    WfIcon { name: "shield"; size: 16; color: theme.accent }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        font.pixelSize: 12
                        color: theme.foreground
                        text: {
                            const rep = desktopSettings.preservationReport || {}
                            const att = rep.attention || []
                            const res = rep.restored || []
                            if (att.length > 0)
                                return att[0].message || qsTr("Protected desktop choices need attention after an update.")
                            if (res.length > 0)
                                return qsTr("Bowerbird restored %1 protected desktop choice(s) after an update.").arg(res.length)
                            return qsTr("An update preservation report is ready to review.")
                        }
                    }

                    WfButton {
                        objectName: "bannerReinstallButton"
                        compact: true
                        primary: true
                        iconName: "terminal"
                        visible: Boolean(desktopSettings.preservationReport && desktopSettings.preservationReport.requiresInstall)
                        enabled: !desktopSettings.busy
                        text: qsTr("Reinstall in terminal…")
                        onClicked: desktopSettings.reinstallMissingProtected()
                    }

                    WfButton {
                        objectName: "openPreservationReport"
                        compact: true
                        text: qsTr("View report…")
                        onClicked: reportDialog.open()
                    }

                    WfButton {
                        objectName: "dismissPreservationBanner"
                        compact: true
                        subtle: true
                        visible: !desktopSettings.preservationReport || !desktopSettings.preservationReport.attention || desktopSettings.preservationReport.attention.length === 0
                        enabled: !desktopSettings.busy
                        text: qsTr("Dismiss")
                        onClicked: desktopSettings.dismissPreservationReport()
                    }
                }
            }

            WfStageBackdrop {
                Layout.fillWidth: true
                Layout.fillHeight: true

                StackLayout {
                    anchors.fill: parent
                    currentIndex: win.tabIndex

                    // Tab 0: Theme palette & live preview.
                    Item {
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 14

                            WfCard {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredWidth: 1
                                color: theme.background

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 14
                                    spacing: 10

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        WfComboBox {
                                            id: sourceTheme
                                            objectName: "themeSource"
                                            model: desktopSettings.themes
                                            currentIndex: Math.max(0, desktopSettings.themes.indexOf(desktopSettings.themeName))
                                            Layout.fillWidth: true
                                            enabled: !desktopSettings.busy
                                        }

                                        WfButton {
                                            compact: true
                                            text: qsTr("Load theme")
                                            enabled: !desktopSettings.busy && sourceTheme.currentIndex >= 0
                                            onClicked: win.loadTheme(sourceTheme.currentText)
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        Label {
                                            text: desktopSettings.themeName + (desktopSettings.dirty ? qsTr(" — edited") : "")
                                            textFormat: Text.PlainText
                                            font.pixelSize: 13
                                            font.weight: Font.DemiBold
                                            color: theme.foreground
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }

                                        WfComboBox {
                                            Layout.preferredWidth: 120
                                            textRole: "label"
                                            valueRole: "value"
                                            model: [{label: qsTr("Dark"), value: "dark"}, {label: qsTr("Light"), value: "light"}]
                                            currentIndex: desktopSettings.palette.mode === "light" ? 1 : 0
                                            enabled: !desktopSettings.busy
                                            onActivated: desktopSettings.setColor("mode", currentValue)
                                            Accessible.name: qsTr("Palette mode")
                                        }
                                    }

                                    ListView {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        clip: true
                                        spacing: 4
                                        model: desktopSettings.colorNames
                                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                        delegate: RowLayout {
                                            id: cRow
                                            required property string modelData
                                            width: ListView.view.width
                                            height: 40
                                            spacing: 10

                                            Rectangle {
                                                Layout.preferredWidth: 22
                                                Layout.preferredHeight: 22
                                                radius: 11
                                                color: /^#[0-9a-fA-F]{6}$/.test(desktopSettings.palette[cRow.modelData])
                                                    ? desktopSettings.palette[cRow.modelData]
                                                    : "transparent"
                                                border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.25)
                                                border.width: 1
                                            }

                                            Label {
                                                text: cRow.modelData.replace(/_/g, " ")
                                                textFormat: Text.PlainText
                                                font.pixelSize: 13
                                                color: theme.foreground
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                            }

                                            WfTextField {
                                                objectName: "palette_" + cRow.modelData
                                                text: desktopSettings.palette[cRow.modelData] || ""
                                                maximumLength: 7
                                                implicitHeight: 32
                                                Layout.preferredWidth: 116
                                                enabled: !desktopSettings.busy && desktopSettings.palette[cRow.modelData] !== undefined
                                                onTextEdited: {
                                                    if (activeFocus && text !== (desktopSettings.palette[cRow.modelData] || ""))
                                                        desktopSettings.setColor(cRow.modelData, text)
                                                }
                                                Accessible.name: cRow.modelData
                                            }
                                        }
                                    }

                                    WfButton {
                                        Layout.fillWidth: true
                                        iconName: "save"
                                        text: qsTr("Save as new theme…")
                                        shortcutHint: "Ctrl+S"
                                        enabled: !desktopSettings.busy
                                        onClicked: naming.open()
                                    }
                                }
                            }

                            WfCard {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredWidth: 1
                                color: theme.background

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 14
                                    spacing: 10

                                    Label {
                                        text: qsTr("Desktop preview")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        color: theme.foreground
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        color: win.previewColor("darker_background", theme.background)
                                        radius: theme.radius
                                        border.width: 1
                                        border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.14)

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 16
                                            spacing: 14

                                            Rectangle {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 34
                                                color: win.previewColor("background", theme.background)

                                                Label {
                                                    anchors.centerIn: parent
                                                    text: "◈    Westfarthing    •    12:00"
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 12
                                                    color: win.previewColor("foreground", theme.foreground)
                                                }
                                            }

                                            Rectangle {
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                color: win.previewColor("background", theme.background)
                                                border.width: 2
                                                border.color: win.previewColor("accent", theme.accent)
                                                radius: theme.radius

                                                ColumnLayout {
                                                    anchors.fill: parent
                                                    anchors.margins: 18
                                                    spacing: 10

                                                    Label {
                                                        text: qsTr("Your desktop, your colors")
                                                        textFormat: Text.PlainText
                                                        font.pixelSize: 20
                                                        font.weight: Font.DemiBold
                                                        color: win.previewColor("foreground", theme.foreground)
                                                        Layout.fillWidth: true
                                                        wrapMode: Text.Wrap
                                                    }

                                                    Label {
                                                        text: qsTr("A sample window and terminal. Application-specific theme overrides are not copied.")
                                                        textFormat: Text.PlainText
                                                        font.pixelSize: 12
                                                        color: win.previewColor("foreground", theme.foreground)
                                                        opacity: 0.78
                                                        Layout.fillWidth: true
                                                        wrapMode: Text.Wrap
                                                    }

                                                    Rectangle {
                                                        Layout.fillWidth: true
                                                        Layout.preferredHeight: 68
                                                        color: win.previewColor("darker_background", theme.background)

                                                        Label {
                                                            anchors.fill: parent
                                                            anchors.margins: 12
                                                            text: "$ echo Westfarthing\nWestfarthing"
                                                            textFormat: Text.PlainText
                                                            font.family: "monospace"
                                                            font.pixelSize: 12
                                                            color: win.previewColor("green", theme.foreground)
                                                        }
                                                    }

                                                    RowLayout {
                                                        spacing: 6
                                                        Repeater {
                                                            model: ["red", "yellow", "green", "cyan", "blue", "magenta"]
                                                            Rectangle {
                                                                required property string modelData
                                                                Layout.fillWidth: true
                                                                Layout.preferredHeight: 24
                                                                radius: Math.min(4, theme.radius)
                                                                color: win.previewColor(modelData, theme.foreground)
                                                            }
                                                        }
                                                    }

                                                    Item { Layout.fillHeight: true }
                                                }
                                            }
                                        }
                                    }

                                    Label {
                                        text: qsTr("This preview does not change the live desktop.")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 12
                                        color: theme.foreground
                                        opacity: 0.58
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                    }

                    // Tab 1: Desktop appearance.
                    Item {
                        ScrollView {
                            id: deskScroll
                            anchors.fill: parent
                            anchors.margins: 16
                            contentWidth: availableWidth
                            clip: true

                            WfCard {
                                width: deskScroll.availableWidth
                                implicitHeight: deskCol.implicitHeight + 36
                                color: theme.background

                                ColumnLayout {
                                    id: deskCol
                                    anchors.fill: parent
                                    anchors.margins: 18
                                    spacing: 14

                                    RowLayout {
                                        Layout.fillWidth: true

                                        Label {
                                            Layout.fillWidth: true
                                            text: qsTr("Desktop appearance")
                                            textFormat: Text.PlainText
                                            font.pixelSize: 16
                                            font.weight: Font.DemiBold
                                            color: theme.foreground
                                        }

                                        WfButton {
                                            iconName: "refresh"
                                            compact: true
                                            text: qsTr("Read current settings")
                                            enabled: !desktopSettings.busy && !desktopSettings.dirty
                                            onClicked: desktopSettings.refreshSettings()
                                        }
                                    }

                                    Label {
                                        visible: !desktopSettings.settingsReady
                                        text: qsTr("Read the current desktop settings to begin.")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 12
                                        color: theme.colors.yellow || "#e0af68"
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                    }

                                    GridLayout {
                                        columns: 4
                                        columnSpacing: 14
                                        rowSpacing: 10
                                        Layout.fillWidth: true
                                        enabled: desktopSettings.settingsReady && !desktopSettings.busy

                                        Label { text: qsTr("Monospace font"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        WfComboBox {
                                            Layout.fillWidth: true
                                            Layout.columnSpan: 3
                                            model: desktopSettings.fonts
                                            currentIndex: model.indexOf(desktopSettings.settings.font)
                                            onActivated: desktopSettings.setSetting("font", currentText)
                                        }

                                        Label { text: qsTr("Text size"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        WfSpinBox { from: 9; to: 20; value: desktopSettings.settings.textSize || 12; onValueModified: if (desktopSettings.settingsReady && value !== desktopSettings.settings.textSize) desktopSettings.setSetting("textSize", value) }

                                        Label { text: qsTr("Window corners"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        WfComboBox {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 160
                                            textRole: "label"
                                            valueRole: "value"
                                            model: [{label: qsTr("Follow theme"), value: "theme"}, {label: qsTr("Sharp"), value: "sharp"}, {label: qsTr("Rounded"), value: "rounded"}]
                                            currentIndex: Math.max(0, model.findIndex(function(a) { return a.value === desktopSettings.settings.corners }))
                                            onActivated: desktopSettings.setSetting("corners", currentValue)
                                        }

                                        Label { text: qsTr("Inner gaps"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        WfSpinBox { from: 0; to: 100; value: desktopSettings.settings.gapsIn || 0; onValueModified: if (desktopSettings.settingsReady && value !== desktopSettings.settings.gapsIn) desktopSettings.setSetting("gapsIn", value) }

                                        Label { text: qsTr("Outer gaps"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        WfSpinBox { from: 0; to: 100; value: desktopSettings.settings.gapsOut || 0; onValueModified: if (desktopSettings.settingsReady && value !== desktopSettings.settings.gapsOut) desktopSettings.setSetting("gapsOut", value) }

                                        Label { text: qsTr("Border width"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        WfSpinBox { from: 0; to: 10; value: desktopSettings.settings.borderWidth || 0; onValueModified: if (desktopSettings.settingsReady && value !== desktopSettings.settings.borderWidth) desktopSettings.setSetting("borderWidth", value) }

                                        Label { text: qsTr("Remove gaps"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        CheckBox {
                                            id: noGapsCheck
                                            onToggled: desktopSettings.setSetting("noGaps", checked)
                                            Binding {
                                                target: noGapsCheck
                                                property: "checked"
                                                value: desktopSettings.settings.noGaps || false
                                            }
                                        }

                                        Label { text: qsTr("Bar position"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        WfComboBox {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 160
                                            textRole: "label"
                                            valueRole: "value"
                                            model: [{label: qsTr("Top"), value: "top"}, {label: qsTr("Bottom"), value: "bottom"}, {label: qsTr("Left"), value: "left"}, {label: qsTr("Right"), value: "right"}]
                                            currentIndex: Math.max(0, model.findIndex(function(a) { return a.value === desktopSettings.settings.barPosition }))
                                            onActivated: desktopSettings.setSetting("barPosition", currentValue)
                                        }

                                        Label { text: qsTr("Bar background"); textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground }
                                        WfComboBox {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 160
                                            textRole: "label"
                                            valueRole: "value"
                                            model: [{label: qsTr("Opaque"), value: "opaque"}, {label: qsTr("Glassy"), value: "glassy"}, {label: qsTr("None"), value: "none"}]
                                            currentIndex: Math.max(0, model.findIndex(function(a) { return a.value === desktopSettings.settings.barBackground }))
                                            onActivated: desktopSettings.setSetting("barBackground", currentValue)
                                        }
                                    }

                                    Label {
                                        text: qsTr("Gap and border controls require the standard Omarchy Lua configuration. Existing custom settings outside Bowerbird's section are preserved.")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 12
                                        color: theme.foreground
                                        opacity: 0.62
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                    }

                    // Tab 2: Default applications.
                    Item {
                        WfCard {
                            anchors.fill: parent
                            anchors.margins: 16
                            color: theme.background

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 18
                                spacing: 12

                                RowLayout {
                                    Layout.fillWidth: true

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Label { text: qsTr("Default applications"); textFormat: Text.PlainText; font.pixelSize: 16; font.weight: Font.DemiBold; color: theme.foreground }
                                        Label { text: qsTr("Choose desktop defaults. Installing an application is a separate action and does not apply the profile."); textFormat: Text.PlainText; font.pixelSize: 12; color: theme.foreground; opacity: 0.65; Layout.fillWidth: true; wrapMode: Text.Wrap }
                                    }

                                    WfButton {
                                        iconName: "refresh"
                                        compact: true
                                        text: qsTr("Refresh applications")
                                        enabled: !desktopSettings.busy
                                        onClicked: desktopSettings.refreshApps()
                                    }
                                }

                                WfCard {
                                    objectName: "preservationMasterCard"
                                    Layout.fillWidth: true
                                    implicitHeight: presHeaderCol.implicitHeight + 20

                                    ColumnLayout {
                                        id: presHeaderCol
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 4

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            CheckBox {
                                                id: preserveMasterCheck
                                                objectName: "preserveAcrossUpdatesCheck"
                                                text: qsTr("Preserve my desktop choices across updates")
                                                enabled: !desktopSettings.busy
                                                onToggled: desktopSettings.setPreservationEnabled(checked)
                                                Binding {
                                                    target: preserveMasterCheck
                                                    property: "checked"
                                                    value: Boolean(desktopSettings.preservation && desktopSettings.preservation.enabled)
                                                }
                                            }

                                            Item { Layout.fillWidth: true }

                                            WfButton {
                                                objectName: "viewPreservationReportButton"
                                                compact: true
                                                subtle: true
                                                visible: desktopSettings.hasPreservationReport
                                                text: qsTr("Update report…")
                                                onClicked: reportDialog.open()
                                            }

                                            WfButton {
                                                objectName: "checkPreservationNowButton"
                                                iconName: "shield"
                                                compact: true
                                                text: qsTr("Check & restore now")
                                                enabled: !desktopSettings.busy && Boolean(desktopSettings.preservation && desktopSettings.preservation.enabled)
                                                onClicked: desktopSettings.checkPreservationNow()
                                            }
                                        }

                                        Label {
                                            text: qsTr("Restores selected repository packages, default apps, and the Super+Shift+F shortcut after Omarchy updates finish. Replacement apps stay installed. Reinstalling an app does not restore deleted application data.")
                                            textFormat: Text.PlainText
                                            font.pixelSize: 11
                                            color: theme.foreground
                                            opacity: 0.65
                                            Layout.fillWidth: true
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }

                                ScrollView {
                                    id: defaultsScroll
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    contentWidth: availableWidth
                                    clip: true

                                    ColumnLayout {
                                        width: defaultsScroll.availableWidth
                                        spacing: 10

                                        Repeater {
                                            model: [
                                                {key: "fileManager", label: qsTr("Folder explorer")},
                                                {key: "browser", label: qsTr("Web browser")},
                                                {key: "terminal", label: qsTr("Terminal")},
                                                {key: "editor", label: qsTr("Editor")},
                                                {key: "pdf", label: qsTr("PDF documents")},
                                                {key: "video", label: qsTr("MP4 video")},
                                                {key: "image", label: qsTr("PNG images")}
                                            ]

                                            RowLayout {
                                                id: appRow
                                                required property var modelData
                                                readonly property var selectedChoice: appChoice.currentIndex >= 0 ? appChoice.model[appChoice.currentIndex] : null
                                                Layout.fillWidth: true
                                                spacing: 10
                                                enabled: desktopSettings.settingsReady && !desktopSettings.busy

                                                Label { text: appRow.modelData.label; textFormat: Text.PlainText; font.pixelSize: 13; color: theme.foreground; Layout.preferredWidth: 145; wrapMode: Text.Wrap }

                                                WfComboBox {
                                                    id: appChoice
                                                    Layout.fillWidth: true
                                                    model: desktopSettings.appChoices[appRow.modelData.key] || []
                                                    textRole: "label"
                                                    valueRole: "id"
                                                    currentIndex: {
                                                        const selected = desktopSettings.settings[appRow.modelData.key]
                                                        for (let i = 0; i < model.length; i++)
                                                            if (model[i].id === selected)
                                                                return i
                                                        return -1
                                                    }
                                                    onActivated: desktopSettings.setSetting(appRow.modelData.key, currentValue)
                                                }

                                                Label {
                                                    text: {
                                                        if (!appRow.selectedChoice)
                                                            return qsTr("Not installed")
                                                        const status = appRow.selectedChoice.installed ? qsTr("Installed") : qsTr("Not installed")
                                                        const repo = appRow.selectedChoice.repository || ""
                                                        const pkg = appRow.selectedChoice.package || ""
                                                        if (pkg.length > 0)
                                                            return status + " · " + (repo.length > 0 ? repo + "/" + pkg : pkg)
                                                        return status
                                                    }
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 11
                                                    color: appRow.selectedChoice && appRow.selectedChoice.installed ? theme.accent : theme.foreground
                                                    opacity: 0.8
                                                    elide: Text.ElideRight
                                                    Layout.preferredWidth: 155
                                                }

                                                CheckBox {
                                                    id: rolePreserveCheck
                                                    objectName: "preserveRole_" + appRow.modelData.key
                                                    text: qsTr("Keep across updates")
                                                    onToggled: desktopSettings.setRoleProtected(appRow.modelData.key, checked)
                                                    Binding {
                                                        target: rolePreserveCheck
                                                        property: "checked"
                                                        value: win.isRolePinned(appRow.modelData.key)
                                                    }
                                                }

                                                WfButton {
                                                    compact: true
                                                    visible: Boolean(appRow.selectedChoice && !appRow.selectedChoice.installed && appRow.selectedChoice.package && appRow.selectedChoice.package.length > 0)
                                                    text: qsTr("Install…")
                                                    enabled: visible
                                                    onClicked: {
                                                        installDialog.role = appRow.modelData.key
                                                        installDialog.appId = appChoice.currentValue
                                                        installDialog.appLabel = appChoice.currentText
                                                        installDialog.open()
                                                    }
                                                }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 12

                                            CheckBox {
                                                id: filesShortcutCheck
                                                text: qsTr("Use the folder explorer for Super+Shift+F")
                                                enabled: desktopSettings.settingsReady && !desktopSettings.busy
                                                onToggled: desktopSettings.setSetting("filesShortcut", checked)
                                                Binding {
                                                    target: filesShortcutCheck
                                                    property: "checked"
                                                    value: desktopSettings.settings.filesShortcut || false
                                                }
                                            }

                                            CheckBox {
                                                id: preserveShortcutCheck
                                                objectName: "preserveFilesShortcutCheck"
                                                text: qsTr("Keep shortcut across updates")
                                                enabled: desktopSettings.settingsReady && !desktopSettings.busy
                                                onToggled: desktopSettings.setFilesShortcutProtected(checked)
                                                Binding {
                                                    target: preserveShortcutCheck
                                                    property: "checked"
                                                    value: Boolean(desktopSettings.preservation && desktopSettings.preservation.protectedSettings && desktopSettings.preservation.protectedSettings.filesShortcut)
                                                }
                                            }

                                            Item { Layout.fillWidth: true }
                                        }

                                        Label {
                                            text: qsTr("Folder defaults affect applications using inode/directory. File-selection dialogs are separate. Lynx keeps its Westfarthing-specific Strata provider.")
                                            textFormat: Text.PlainText
                                            font.pixelSize: 12
                                            color: theme.foreground
                                            opacity: 0.62
                                            Layout.fillWidth: true
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Tab 3: Applications in the launcher.
                    Item {
                        WfCard {
                            anchors.fill: parent
                            anchors.margins: 16
                            color: theme.background

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 18
                                spacing: 12

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    WfTextField {
                                        id: appSearch
                                        placeholderText: qsTr("Search applications…")
                                        Layout.fillWidth: true
                                    }

                                    WfButton {
                                        iconName: "refresh"
                                        compact: true
                                        text: qsTr("Refresh")
                                        enabled: !desktopSettings.busy
                                        onClicked: desktopSettings.refreshApps()
                                    }

                                    WfButton {
                                        iconName: "plus"
                                        compact: true
                                        primary: true
                                        text: qsTr("Add shortcut…")
                                        enabled: !desktopSettings.busy
                                        onClicked: newLauncher.open()
                                    }
                                }

                                Label {
                                    text: qsTr("Show only changes app-launcher visibility (~/.local/share/applications) and never installs or removes software. Keep installed protects repository packages across Omarchy updates.")
                                    textFormat: Text.PlainText
                                    font.pixelSize: 11
                                    color: theme.foreground
                                    opacity: 0.64
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                }

                                ListView {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    spacing: 5
                                    model: desktopSettings.launchers.filter(function(a) {
                                        return (a.name + " " + a.id + " " + (a.package || "")).toLowerCase().indexOf(appSearch.text.toLowerCase()) >= 0
                                    })
                                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                    delegate: WfCard {
                                        id: lCard
                                        required property var modelData
                                        readonly property bool pkgProtected: win.isPkgPinned(lCard.modelData.package || "")
                                        width: ListView.view.width
                                        height: 58

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 12
                                            spacing: 10

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 1

                                                Label {
                                                    text: lCard.modelData.name
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                    color: theme.foreground
                                                }

                                                Label {
                                                    text: {
                                                        let line = lCard.modelData.id
                                                        const pkg = lCard.modelData.package || ""
                                                        const repo = lCard.modelData.repository || ""
                                                        if (pkg.length > 0)
                                                            line += " · " + (repo.length > 0 ? repo + "/" + pkg : pkg)
                                                        if (lCard.modelData.restricted)
                                                            line += qsTr(" — desktop-restricted")
                                                        return line
                                                    }
                                                    opacity: 0.6
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 11
                                                    color: theme.foreground
                                                }
                                            }

                                            CheckBox {
                                                id: keepPkgCheck
                                                objectName: "keepPkg_" + (lCard.modelData.package || lCard.modelData.id)
                                                visible: Boolean(lCard.modelData.protectablePackage)
                                                enabled: !desktopSettings.busy && Boolean(lCard.modelData.protectablePackage)
                                                text: qsTr("Keep installed")
                                                onToggled: desktopSettings.setPackageProtected(
                                                    lCard.modelData.package || "",
                                                    lCard.modelData.id,
                                                    lCard.modelData.name,
                                                    lCard.modelData.executable || "",
                                                    lCard.modelData.repository || "",
                                                    checked)
                                                Binding {
                                                    target: keepPkgCheck
                                                    property: "checked"
                                                    value: lCard.pkgProtected
                                                }
                                            }

                                            WfButton {
                                                objectName: "removeStopProtecting_" + (lCard.modelData.package || lCard.modelData.id)
                                                visible: Boolean(lCard.modelData.protectablePackage) && lCard.pkgProtected
                                                enabled: !desktopSettings.busy
                                                compact: true
                                                danger: true
                                                subtle: true
                                                iconName: "trash"
                                                text: qsTr("Remove and stop protecting…")
                                                onClicked: {
                                                    removeProtectedDialog.packageName = lCard.modelData.package || ""
                                                    removeProtectedDialog.appLabel = lCard.modelData.name
                                                    removeProtectedDialog.open()
                                                }
                                            }

                                            CheckBox {
                                                id: showCheck
                                                text: lCard.modelData.protected ? qsTr("Internal entry") : qsTr("Show")
                                                enabled: !lCard.modelData.protected && !desktopSettings.busy
                                                onToggled: desktopSettings.setLauncherVisible(lCard.modelData.id, checked)
                                                Binding {
                                                    target: showCheck
                                                    property: "checked"
                                                    value: lCard.modelData.protected ? lCard.modelData.shown : (desktopSettings.visibility[lCard.modelData.id] || false)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Tab 4: Configuration profiles.
                    Item {
                        WfCard {
                            anchors.fill: parent
                            anchors.margins: 16
                            color: theme.background

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 18
                                spacing: 12

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Configuration profiles")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 16
                                        font.weight: Font.DemiBold
                                        color: theme.foreground
                                    }

                                    WfButton {
                                        iconName: "save"
                                        compact: true
                                        primary: true
                                        text: qsTr("Save profile…")
                                        enabled: !desktopSettings.busy && desktopSettings.settingsReady
                                        onClicked: {
                                            profileNaming.duplicate = false
                                            profileNaming.open()
                                        }
                                    }

                                    WfButton {
                                        iconName: "upload"
                                        compact: true
                                        text: qsTr("Import…")
                                        enabled: !desktopSettings.busy
                                        onClicked: settingsImportPicker.openFile()
                                    }

                                    WfButton {
                                        iconName: "refresh"
                                        compact: true
                                        subtle: true
                                        tooltipText: qsTr("Refresh")
                                        enabled: !desktopSettings.busy
                                        onClicked: desktopSettings.refreshProfiles()
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    CheckBox { objectName: "bundleWallpapers"; text: qsTr("Wallpaper files"); checked: desktopSettings.bundleWallpapers; enabled: !desktopSettings.busy; onToggled: desktopSettings.bundleWallpapers = checked }
                                    CheckBox { objectName: "bundleShortcuts"; text: qsTr("Launcher and keyboard shortcuts"); checked: desktopSettings.bundleShortcuts; enabled: !desktopSettings.busy; onToggled: desktopSettings.bundleShortcuts = checked }
                                    CheckBox { objectName: "bundleWow"; text: qsTr("WoW settings and addons"); checked: desktopSettings.bundleWow; enabled: !desktopSettings.busy; onToggled: desktopSettings.bundleWow = checked }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    WfButton { compact: true; text: qsTr("Choose WoW folder…"); enabled: !desktopSettings.busy; onClicked: { win.choosingWowFolder = true; settingsExportPicker.openDirectory() } }
                                    Label { Layout.fillWidth: true; text: desktopSettings.wowFolder.toString() || qsTr("Select _retail_, _classic_, or another version folder containing WTF and Interface."); textFormat: Text.PlainText; color: theme.foreground; wrapMode: Text.Wrap; elide: Text.ElideMiddle }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Save includes the selected files. Close WoW first. Exported bundles may contain account names and addon data; share only with people you trust.")
                                    textFormat: Text.PlainText; color: theme.foreground; wrapMode: Text.Wrap
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    WfButton { objectName: "restoreProfileFiles"; compact: true; text: qsTr("Restore bundled files…"); enabled: !desktopSettings.busy && profiles.currentIndex >= 0; onClicked: desktopSettings.previewProfileFiles(desktopSettings.profiles[profiles.currentIndex]) }
                                    WfButton { objectName: "undoProfileFiles"; compact: true; text: qsTr("Undo file restore…"); enabled: !desktopSettings.busy && desktopSettings.canUndoFiles; onClicked: undoFiles.open() }
                                }

                                ListView {
                                    id: profiles
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    spacing: 4
                                    model: desktopSettings.profiles
                                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                    delegate: WfCard {
                                        id: pRow
                                        required property string modelData
                                        required property int index
                                        width: ListView.view.width
                                        height: 40
                                        accented: ListView.isCurrentItem

                                        Label {
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 12
                                            verticalAlignment: Text.AlignVCenter
                                            text: pRow.modelData
                                            textFormat: Text.PlainText
                                            font.pixelSize: 13
                                            color: theme.foreground
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: profiles.currentIndex = pRow.index
                                            onDoubleClicked: win.loadProfile(pRow.modelData)
                                        }
                                    }

                                    Label {
                                        anchors.centerIn: parent
                                        visible: profiles.count === 0
                                        text: qsTr("No saved profiles yet.")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 13
                                        color: theme.foreground
                                        opacity: 0.56
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    enabled: !desktopSettings.busy && profiles.currentIndex >= 0

                                    WfButton { compact: true; text: qsTr("Load profile"); onClicked: win.loadProfile(desktopSettings.profiles[profiles.currentIndex]) }
                                    WfButton { compact: true; text: qsTr("Duplicate…"); onClicked: { profileNaming.duplicate = true; profileNaming.source = desktopSettings.profiles[profiles.currentIndex]; profileNaming.open() } }
                                    WfButton { compact: true; iconName: "save"; text: qsTr("Export…"); onClicked: { win.choosingWowFolder = false; win.exportName = desktopSettings.profiles[profiles.currentIndex]; settingsExportPicker.openDirectory() } }
                                    WfButton { compact: true; danger: true; iconName: "clear"; text: qsTr("Delete profile…"); onClicked: { deleteProfile.profileName = desktopSettings.profiles[profiles.currentIndex]; deleteProfile.open() } }
                                }
                            }
                        }
                    }
                }
            }

            WfStatusBar {
                statusText: desktopSettings.busy ? qsTr("Working…") : (desktopSettings.dirty ? qsTr("Unsaved changes") : qsTr("Ready"))
                statusTone: desktopSettings.dirty ? "warning" : "active"
                message: desktopSettings.message

                WfButton {
                    objectName: "discardDraftChanges"
                    compact: true
                    danger: true
                    visible: desktopSettings.dirty
                    enabled: !desktopSettings.busy && desktopSettings.dirty
                    text: qsTr("Discard draft changes")
                    onClicked: {
                        win.pendingTheme = ""
                        win.pendingProfile = ""
                        win.discardClose = false
                        discard.open()
                    }
                }

                WfButton {
                    objectName: "restoreSettings"
                    iconName: "undo"
                    compact: true
                    text: qsTr("Restore previous…")
                    enabled: !desktopSettings.busy && desktopSettings.canRestore
                    onClicked: win.review(true)
                }

                WfButton {
                    objectName: "reviewSettings"
                    iconName: "check"
                    compact: true
                    primary: true
                    text: qsTr("Review changes…")
                    enabled: !desktopSettings.busy
                    onClicked: win.review(false)
                }
            }
        }
    }

    WfDialog {
        id: fileConfirmation
        objectName: "fileRestoreConfirmation"
        title: qsTr("Review bundled file restoration")
        width: Math.min(760, win.width - 48)
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: { trustFiles.checked = false; standardButton(Dialog.Ok).enabled = false }
        onAccepted: desktopSettings.restoreProfileFiles(trustFiles.checked)
        onRejected: desktopSettings.clearFileReview()
        contentItem: ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(360, win.height * 0.42)
                clip: true
                model: desktopSettings.fileReview
                ScrollBar.vertical: ScrollBar {}
                delegate: Label { required property string modelData; width: ListView.view.width; text: modelData; textFormat: Text.PlainText; wrapMode: Text.Wrap; color: theme.foreground; bottomPadding: 8 }
            }
            CheckBox {
                id: trustFiles
                objectName: "trustProfileFiles"
                text: qsTr("I trust these shortcuts and addons, and WoW is closed.")
                onToggled: fileConfirmation.standardButton(Dialog.Ok).enabled = checked
            }
        }
    }
    WfDialog {
        id: undoFiles
        title: qsTr("Undo the last bundled file restore?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Label { text: qsTr("Close WoW first. Files changed since restoration will block undo. Previous files will be recovered from the backup."); textFormat: Text.PlainText; wrapMode: Text.Wrap; color: theme.foreground }
        onAccepted: desktopSettings.undoProfileFiles()
    }

    WfDialog {
        id: profileNaming
        property bool duplicate: false
        property string source: ""
        title: duplicate ? qsTr("Duplicate profile") : qsTr("Save profile")
        standardButtons: Dialog.Save | Dialog.Cancel
        contentItem: WfTextField {
            id: profileNameField
            placeholderText: qsTr("Name, e.g. focused-work")
            maximumLength: 64
            LayoutMirroring.enabled: win.rightToLeft
        }
        onOpened: profileNameField.forceActiveFocus()
        onAccepted: {
            if (duplicate)
                desktopSettings.duplicateProfile(source, profileNameField.text)
            else
                desktopSettings.saveProfile(profileNameField.text)
        }
    }

    WfDialog {
        id: deleteProfile
        property string profileName
        title: qsTr("Delete profile %1?").arg(profileName)
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: desktopSettings.removeProfile(profileName)
    }

    WfDialog {
        id: newLauncher
        title: qsTr("Add an application shortcut")
        standardButtons: Dialog.Save | Dialog.Cancel
        contentItem: ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 8

            WfTextField { id: launcherName; placeholderText: qsTr("Shortcut name"); Layout.fillWidth: true }
            WfTextField { id: launcherProgram; placeholderText: qsTr("Executable name or absolute path"); Layout.fillWidth: true }
            WfTextField { id: launcherArgs; placeholderText: qsTr("Arguments (optional, double-quote spaces)"); Layout.fillWidth: true }
            CheckBox { id: launcherTerminal; text: qsTr("Run in a terminal") }
            Label {
                text: qsTr("This creates a shortcut; it does not run the command. Use the application list to hide it later.")
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: theme.foreground
                opacity: 0.65
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }
        }
        onAccepted: desktopSettings.addLauncher(launcherName.text, launcherProgram.text, launcherArgs.text, launcherTerminal.checked)
    }

    WfDialog {
        id: removeProtectedDialog
        objectName: "removeProtectedDialog"
        property string packageName: ""
        property string appLabel: ""
        title: qsTr("Remove %1 and stop protecting?").arg(appLabel)
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Label {
            text: qsTr("Bowerbird will stop protecting %1 (%2) across Omarchy updates and open a terminal to remove the package. If it was your active default, choose another default application afterward.").arg(removeProtectedDialog.appLabel, removeProtectedDialog.packageName)
            textFormat: Text.PlainText
            color: theme.foreground
            wrapMode: Text.Wrap
            LayoutMirroring.enabled: win.rightToLeft
        }
        onAccepted: desktopSettings.removeAndStopProtecting(packageName, "")
    }

    WfDialog {
        id: reportDialog
        objectName: "preservationReportDialog"
        title: qsTr("Update preservation report")
        width: Math.min(640, parent ? parent.width - 48 : 640)
        standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            spacing: 10
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            ScrollView {
                id: reportScroll
                Layout.fillWidth: true
                implicitHeight: 340
                contentWidth: availableWidth
                clip: true

                ColumnLayout {
                    width: reportScroll.availableWidth
                    spacing: 10

                    Label {
                        visible: Boolean(desktopSettings.preservationReport && desktopSettings.preservationReport.timestamp)
                        text: qsTr("Last checked: %1").arg((desktopSettings.preservationReport && desktopSettings.preservationReport.timestamp) || "")
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: theme.foreground
                        opacity: 0.62
                    }

                    Label {
                        visible: Boolean(desktopSettings.preservationReport && desktopSettings.preservationReport.attention && desktopSettings.preservationReport.attention.length > 0)
                        text: qsTr("Needs attention")
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: theme.foreground
                    }

                    Repeater {
                        model: (desktopSettings.preservationReport && desktopSettings.preservationReport.attention) || []

                        WfCard {
                            id: attCard
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: attCol.implicitHeight + 16

                            ColumnLayout {
                                id: attCol
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 6

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                    color: theme.foreground
                                    text: attCard.modelData.message || ""
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    WfButton {
                                        objectName: "replaceConflict_" + (attCard.modelData.target || "")
                                        compact: true
                                        primary: true
                                        iconName: "terminal"
                                        visible: Boolean(attCard.modelData.canReplaceInTerminal && attCard.modelData.conflictingPackage)
                                        enabled: !desktopSettings.busy
                                        text: qsTr("Replace %1 with %2 in terminal…").arg(attCard.modelData.conflictingPackage || "", attCard.modelData.target || "")
                                        onClicked: desktopSettings.resolveProtectedConflict(attCard.modelData.target, attCard.modelData.conflictingPackage)
                                    }

                                    WfButton {
                                        objectName: "acceptCurrent_" + (attCard.modelData.target || "")
                                        compact: true
                                        visible: attCard.modelData.code === "default-waiting-for-app" && Boolean(attCard.modelData.actual)
                                        enabled: !desktopSettings.busy
                                        text: qsTr("Keep %1 as default").arg(attCard.modelData.actual || "")
                                        onClicked: desktopSettings.acceptCurrentDefaultForRole(attCard.modelData.target)
                                    }

                                    WfButton {
                                        objectName: "stopProtecting_" + (attCard.modelData.target || "")
                                        compact: true
                                        danger: true
                                        subtle: true
                                        visible: attCard.modelData.code !== "default-waiting-for-app"
                                            && attCard.modelData.code !== "shortcut-waiting-for-app"
                                            && attCard.modelData.code !== "shortcut-blocked"
                                            && attCard.modelData.code !== "query-failed"
                                            && attCard.modelData.code !== "default-restore-failed"
                                        enabled: !desktopSettings.busy
                                        text: qsTr("Stop protecting %1").arg(attCard.modelData.target || "")
                                        onClicked: desktopSettings.stopProtectingPackageNow(attCard.modelData.target)
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        visible: Boolean(desktopSettings.preservationReport && desktopSettings.preservationReport.restored && desktopSettings.preservationReport.restored.length > 0)
                        text: qsTr("Restorations completed")
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: theme.foreground
                    }

                    Repeater {
                        model: (desktopSettings.preservationReport && desktopSettings.preservationReport.restored) || []

                        Label {
                            required property var modelData
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            font.pixelSize: 12
                            color: theme.accent
                            text: "+ " + (modelData.detail || "")
                        }
                    }

                    Label {
                        visible: Boolean(desktopSettings.preservationReport && desktopSettings.preservationReport.detected && desktopSettings.preservationReport.detected.length > 0)
                        text: qsTr("Changes detected")
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: theme.foreground
                    }

                    Repeater {
                        model: (desktopSettings.preservationReport && desktopSettings.preservationReport.detected) || []

                        Label {
                            required property var modelData
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            font.pixelSize: 12
                            color: theme.foreground
                            opacity: 0.82
                            text: "• " + (modelData.detail || "")
                        }
                    }

                    Label {
                        visible: !desktopSettings.preservationReport
                            || (((desktopSettings.preservationReport.attention || []).length === 0)
                                && ((desktopSettings.preservationReport.restored || []).length === 0)
                                && ((desktopSettings.preservationReport.detected || []).length === 0))
                        text: qsTr("No post-update deviations were detected.")
                        textFormat: Text.PlainText
                        font.pixelSize: 12
                        color: theme.foreground
                        opacity: 0.65
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                WfButton {
                    objectName: "reportReinstallButton"
                    compact: true
                    primary: true
                    iconName: "terminal"
                    visible: Boolean(desktopSettings.preservationReport && desktopSettings.preservationReport.requiresInstall)
                    enabled: !desktopSettings.busy
                    text: qsTr("Reinstall missing packages in terminal…")
                    onClicked: desktopSettings.reinstallMissingProtected()
                }

                WfButton {
                    objectName: "reportRecheckButton"
                    compact: true
                    iconName: "refresh"
                    enabled: !desktopSettings.busy
                    text: qsTr("Check & restore now")
                    onClicked: desktopSettings.checkPreservationNow()
                }

                Item { Layout.fillWidth: true }

                WfButton {
                    objectName: "acknowledgeReportButton"
                    compact: true
                    visible: Boolean(desktopSettings.preservationReport && !desktopSettings.preservationReport.acknowledged)
                    enabled: !desktopSettings.busy
                    text: qsTr("Mark reviewed")
                    onClicked: desktopSettings.dismissPreservationReport()
                }
            }
        }
    }

    WfDialog {
        id: installDialog
        property string role
        property string appId
        property string appLabel
        title: qsTr("Install %1?").arg(appLabel)
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Label {
            text: qsTr("A terminal will open the package manager. Review any authentication prompt there. Close the terminal when finished, then refresh the application list.")
            textFormat: Text.PlainText
            color: theme.foreground
            wrapMode: Text.Wrap
            LayoutMirroring.enabled: win.rightToLeft
        }
        onAccepted: desktopSettings.installApp(role, appId)
    }

    WfDialog {
        id: naming
        title: qsTr("Save a new theme")
        standardButtons: Dialog.Save | Dialog.Cancel
        contentItem: WfTextField {
            id: themeName
            placeholderText: qsTr("Name, e.g. evening-blue")
            maximumLength: 48
            LayoutMirroring.enabled: win.rightToLeft
        }
        onOpened: themeName.forceActiveFocus()
        onAccepted: desktopSettings.saveTheme(themeName.text)
    }

    WfDialog {
        id: confirmation
        objectName: "settingsConfirmation"
        title: win.restoring ? qsTr("Restore desktop settings?") : qsTr("Apply desktop settings?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: ScrollView {
            implicitWidth: 520
            implicitHeight: 300
            contentWidth: availableWidth
            clip: true
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                width: parent.width
                text: desktopSettings.review.join("\n") + "\n\n" + qsTr("Applications may refresh or need reopening. A restore point is saved before changes.")
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: theme.foreground
            }
        }
        onAccepted: {
            if (win.restoring)
                desktopSettings.restore()
            else
                desktopSettings.apply()
        }
        onRejected: desktopSettings.clearReview()
    }

    WfDialog {
        id: discard
        objectName: "settingsDiscard"
        title: qsTr("Discard unsaved edits?")
        standardButtons: Dialog.Discard | Dialog.Cancel
        onDiscarded: {
            desktopSettings.discardEdits()
            if (win.discardClose) {
                win.allowClose = true
                win.close()
            } else if (win.pendingProfile.length > 0) {
                desktopSettings.loadProfile(win.pendingProfile)
            } else if (win.pendingTheme.length > 0 && win.pendingTheme !== desktopSettings.themeName) {
                desktopSettings.loadTheme(win.pendingTheme)
            }
            win.pendingProfile = ""
            win.pendingTheme = ""
        }
    }

    WfHelpOverlay {
        id: help
        rtl: win.rightToLeft
        heading: qsTr("Bowerbird help")
        summary: qsTr("Personalize Omarchy themes, desktop appearance, default apps, launcher visibility, and bundled configuration profiles. Nothing applies until reviewed, and a restore point is saved automatically.")
        shortcuts: [
            { keys: "Ctrl+1 – Ctrl+5", action: qsTr("Switch section") },
            { keys: "Ctrl+S", action: qsTr("Save as new theme…") },
            { keys: "Ctrl+N", action: qsTr("New item in active section") },
            { keys: "F1 / Ctrl+?", action: qsTr("Show or hide keyboard shortcuts") },
            { keys: "Ctrl+W / Ctrl+Q", action: qsTr("Close") }
        ]
    }
}

import QtQuick
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "BarModel.js" as BarModel

Column {
  id: root
  required property var preferences
  required property var strings
  property bool writable: false
  property string errorText: ""
  property string category: "clipboard"
  signal save(var value)
  spacing: Style.space(8)

  function setValue(key, value) {
    var next = Object.assign({}, root.preferences)
    next[key] = value
    root.save(next)
  }

  component Label: Text {
    width: root.width
    textFormat: Text.PlainText
    wrapMode: Text.WordWrap
    color: Commons.Color.popups.text
    font.family: Style.font.family
    font.pixelSize: Style.font.body
  }

  Label { text: root.strings.t("settings.hint") }
  Label {
    visible: !root.writable || root.errorText !== ""
    text: root.errorText || root.strings.t("settings.unavailable")
    color: Commons.Color.urgent
  }

  Button {
    objectName: "defaultCategory"
    width: parent.width
    focusable: true
    bordered: true
    enabled: root.writable
    text: BarModel.plain(root.strings.t("settings.defaultCategory").arg(root.strings.t("cat." + root.preferences.defaultCategory)))
    onClicked: {
      var categories = BarModel.categories().map(function(c) { return c.id })
      root.setValue("defaultCategory", categories[(categories.indexOf(root.preferences.defaultCategory) + 1) % categories.length])
    }
  }
  Button {
    objectName: "rightClickAction"
    width: parent.width
    focusable: true
    bordered: true
    enabled: root.writable
    text: BarModel.plain(root.strings.t("settings.rightClick").arg(root.strings.t("settings.right." + root.preferences.rightClick)))
    onClicked: {
      var actions = ["toggle", "popup", "settings", "none"]
      root.setValue("rightClick", actions[(actions.indexOf(root.preferences.rightClick) + 1) % actions.length])
    }
  }
  Label { text: root.strings.t("settings.presets") }
  Row {
    width: parent.width
    spacing: Style.space(6)
    Repeater {
      model: root.preferences.presets
      delegate: Button {
        required property int index
        required property var modelData
        objectName: "preset_" + index
        width: (root.width - Style.space(12)) / 3
        enabled: root.writable
        focusable: true
        bordered: true
        text: BarModel.plain(root.strings.t("owl.minutes").arg(Commons.I18n.formatNumber(modelData)))
        onClicked: {
          var choices = [15, 30, 60, 120, 240]
          var next = root.preferences.presets.slice()
          next[index] = choices[(choices.indexOf(modelData) + 1) % choices.length]
          root.setValue("presets", next)
        }
      }
    }
  }

  Label { text: root.strings.t("favorites.order"); font.bold: true }
  Label { visible: root.preferences.favorites.length === 0; text: root.strings.t("favorites.empty") }
  Repeater {
    model: BarModel.favoriteTools(root.preferences)
    delegate: Row {
      required property int index
      required property var modelData
      width: root.width
      spacing: Style.space(4)
      Text {
        width: parent.width - up.width - down.width - remove.width - parent.spacing * 3
        height: up.height
        verticalAlignment: Text.AlignVCenter
        textFormat: Text.PlainText
        text: modelData.animal
        elide: Text.ElideRight
        color: Commons.Color.popups.text
        font.family: Style.font.family
        font.pixelSize: Style.font.body
      }
      Button {
        id: up
        objectName: "up_" + modelData.id
        text: "↑"
        enabled: root.writable && index > 0
        focusable: true
        tooltipText: BarModel.plain(root.strings.t("favorites.up").arg(modelData.animal))
        Accessible.name: tooltipText
        onClicked: root.save(BarModel.moveFavorite(root.preferences, modelData.id, -1))
      }
      Button {
        id: down
        objectName: "down_" + modelData.id
        text: "↓"
        enabled: root.writable && index < root.preferences.favorites.length - 1
        focusable: true
        tooltipText: BarModel.plain(root.strings.t("favorites.down").arg(modelData.animal))
        Accessible.name: tooltipText
        onClicked: root.save(BarModel.moveFavorite(root.preferences, modelData.id, 1))
      }
      Button {
        id: remove
        text: "×"
        enabled: root.writable
        focusable: true
        tooltipText: BarModel.plain(root.strings.t("favorites.remove").arg(modelData.animal))
        Accessible.name: tooltipText
        onClicked: root.save(BarModel.toggleFavorite(root.preferences, modelData.id))
      }
    }
  }

  Label { text: root.strings.t("settings.tools"); font.bold: true }
  Grid {
    width: parent.width
    columns: 3
    spacing: Style.space(4)
    Repeater {
      model: BarModel.categories()
      delegate: Button {
        required property var modelData
        width: (root.width - Style.space(8)) / 3
        focusable: true
        bordered: true
        selected: root.category === modelData.id
        text: BarModel.plain(root.strings.t(modelData.key))
        onClicked: root.category = modelData.id
      }
    }
  }
  Repeater {
    model: BarModel.toolsForCategory(root.category)
    delegate: ToolRow {
      required property var modelData
      width: root.width
      tool: modelData
      strings: root.strings
      favorite: root.preferences.favorites.indexOf(modelData.id) >= 0
      writable: root.writable
      editing: true
      shown: root.preferences.hidden.indexOf(modelData.id) < 0
      onToggleVisibility: root.save(BarModel.toggleHidden(root.preferences, modelData.id))
      onToggleFavorite: root.save(BarModel.toggleFavorite(root.preferences, modelData.id))
    }
  }
}

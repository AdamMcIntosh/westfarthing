import QtQuick
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "BarModel.js" as BarModel

Row {
  id: root
  required property var tool
  required property var strings
  property bool favorite: false
  property bool writable: true
  property bool editing: false
  property bool shown: true
  signal toggleVisibility()
  signal launch()
  signal toggleFavorite()
  spacing: Style.space(4)

  Button {
    width: Math.max(0, root.width - star.width - root.spacing - (root.editing ? visibilityButton.width + root.spacing : 0))
    focusable: true
    leftAlign: true
    text: BarModel.plain(root.tool.animal + " — " + root.strings.t(root.tool.key))
    tooltipText: text
    opacity: root.shown ? 1 : 0.55
    onClicked: if (root.editing) { if (root.writable) root.toggleVisibility() } else root.launch()
  }
  Button {
    id: star
    objectName: "favorite_" + root.tool.id
    enabled: root.writable && root.shown
    focusable: true
    text: root.favorite ? "★" : "☆"
    selected: root.favorite
    tooltipText: BarModel.plain(root.strings.t(root.favorite ? "favorites.remove" : "favorites.add").arg(root.tool.animal))
    Accessible.name: tooltipText
    onClicked: root.toggleFavorite()
  }
  Button {
    id: visibilityButton
    objectName: "visibility_" + root.tool.id
    visible: root.editing
    enabled: root.writable
    focusable: true
    text: root.shown ? "✓" : "−"
    tooltipText: BarModel.plain(root.strings.t(root.shown ? "settings.shown" : "settings.hidden"))
    Accessible.name: BarModel.plain(root.tool.animal + ": " + tooltipText)
    onClicked: root.toggleVisibility()
  }
}

pragma Singleton
import QtQuick

QtObject {
    readonly property var themes: [
        { id: "kadrio-dark", name: "Kadrio Dark", background: "#14151e", window: "#1d1e29",
          text: "#f4f3fa", button: "#30313f", light: "#3d3f51", midlight: "#444557",
          base: "#181923", highlight: "#664940", accent: "#ffad83", error: "#ffb78f" }
    ]
    property string selected: "kadrio-dark"
    readonly property var colors: themes.find(t => t.id === selected) ?? themes[0]
}

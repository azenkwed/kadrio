pragma Singleton
import QtQuick

QtObject {
    readonly property var themes: [
        { id: "kadrio-dark", name: "Kadrio Dark" },
        { id: "kadrio-light", name: "Kadrio Light" },
        { id: "system", name: qsTr("Follow system appearance") }
    ]
    property string selected: "kadrio-dark"
    property int systemScheme: Qt.styleHints.colorScheme
    readonly property bool useLight: selected === "kadrio-light"
        || (selected === "system" && systemScheme === Qt.ColorScheme.Light)
    readonly property var colors: useLight ? lightPalette : darkPalette

    readonly property var darkPalette: ({
        background: "#14151e", window: "#1d1e29", base: "#181923",
        text: "#f4f3fa", muted: "#b9bac7", button: "#30313f",
        light: "#3d3f51", midlight: "#444557", hover: "#30323e",
        pressed: "#464755", highlight: "#664940", selection: "#3d3034",
        accent: "#ffad83", onAccent: "#201d28", accentHover: "#ffc3a0",
        accentPressed: "#ec936a", error: "#ffb78f", errorBackground: "#36242b",
        track: "#55576a", overlay: "#d914151e", divider: "#878a9d"
    })
    readonly property var lightPalette: ({
        background: "#f3f4f8", window: "#fafafd", base: "#ffffff",
        text: "#202231", muted: "#56596c", button: "#e6e8f0",
        light: "#eef0f5", midlight: "#c2c6d4", hover: "#e2e5ef",
        pressed: "#cdd1df", highlight: "#ffd9c5", selection: "#ffe9dc",
        accent: "#9c3d10", onAccent: "#ffffff", accentHover: "#873108",
        accentPressed: "#702806", error: "#982738", errorBackground: "#ffe6e9",
        track: "#a6aabb", overlay: "#ebf3f4f8", divider: "#727484"
    })
}

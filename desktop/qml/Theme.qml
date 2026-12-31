pragma Singleton
import QtQuick

QtObject {
    readonly property var themes: [
        { id: "kadrio-dark", name: "Kadrio Dark" },
        { id: "kadrio-light", name: "Kadrio Light" },
        { id: "system", name: qsTr("Follow system appearance") },
        { id: "midnight-black", name: qsTr("Midnight Black") },
        { id: "ocean-blue", name: qsTr("Ocean Blue") },
        { id: "high-contrast", name: qsTr("High Contrast") }
    ]
    property string selected: "kadrio-dark"
    property int scalePercent: 100

    function fitScale(area, logicalWidth, logicalHeight) {
        if (!area || !area.width || !area.height)
            return 1
        return Math.min(scalePercent / 100, Math.max(1, Math.min(
            area.width / Math.max(1, logicalWidth), area.height / Math.max(1, logicalHeight))))
    }

    property int systemScheme: Qt.styleHints.colorScheme
    readonly property var colors: {
        switch (selected) {
        case "kadrio-light": return lightPalette
        case "system": return systemScheme === Qt.ColorScheme.Light ? lightPalette : darkPalette
        case "midnight-black": return midnightPalette
        case "ocean-blue": return oceanPalette
        case "high-contrast": return contrastPalette
        default: return darkPalette
        }
    }

    readonly property var darkPalette: ({
        background: "#14151e", window: "#1d1e29", base: "#181923",
        text: "#f4f3fa", muted: "#b9bac7", button: "#30313f",
        light: "#3d3f51", midlight: "#444557", hover: "#30323e",
        pressed: "#464755", highlight: "#664940", selection: "#3d3034",
        accent: "#ffad83", onAccent: "#201d28", accentHover: "#ffc3a0",
        accentPressed: "#ec936a", error: "#ffb78f", errorBackground: "#36242b",
        track: "#55576a", overlay: "#d914151e", divider: "#878a9d"
    })
    readonly property var midnightPalette: ({
        background: "#000000", window: "#080808", base: "#000000",
        text: "#f6f6f6", muted: "#bdbdbd", button: "#202020",
        light: "#303030", midlight: "#505050", hover: "#282828",
        pressed: "#454545", highlight: "#573d2e", selection: "#38271e",
        accent: "#ffae77", onAccent: "#100900", accentHover: "#ffc59e",
        accentPressed: "#ee9460", error: "#ffa7a7", errorBackground: "#390c12",
        track: "#606060", overlay: "#ed000000", divider: "#999999"
    })
    readonly property var oceanPalette: ({
        background: "#06182c", window: "#0c2844", base: "#071f36",
        text: "#effaff", muted: "#b4d5e8", button: "#183f60",
        light: "#205276", midlight: "#326384", hover: "#194968",
        pressed: "#255d80", highlight: "#125375", selection: "#104362",
        accent: "#65f0ed", onAccent: "#052337", accentHover: "#9cffff",
        accentPressed: "#46cdd0", error: "#ffc2bc", errorBackground: "#482638",
        track: "#5785a4", overlay: "#ed06182c", divider: "#81b5d4"
    })
    readonly property var contrastPalette: ({
        background: "#000000", window: "#000000", base: "#000000",
        text: "#ffffff", muted: "#ffffff", button: "#242424",
        light: "#004678", midlight: "#505050", hover: "#003e65",
        pressed: "#004678", highlight: "#00618a", selection: "#003e65",
        accent: "#ffff00", onAccent: "#000000", accentHover: "#ffffff",
        accentPressed: "#00ffff", error: "#ffffff", errorBackground: "#780020",
        track: "#777777", overlay: "#000000", divider: "#ffffff"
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

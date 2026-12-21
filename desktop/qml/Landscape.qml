import QtQuick

// A generated test scene. The sun follows media time, including paused seeks.
Item {
    id: scene
    property real progress: 0

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: "#12162e" }
            GradientStop { position: 0.32; color: "#494571" }
            GradientStop { position: 0.59; color: "#cb7780" }
            GradientStop { position: 0.72; color: "#ffc18c" }
        }
    }

    Canvas {
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            for (let i = 1; i < 145; ++i) {
                const x = width * ((i * 0.61803) % 1)
                const y = height * ((Math.sin(i * 35) + 1) * 0.22)
                ctx.fillStyle = Qt.rgba(1, 0.93, 0.85, 0.18 + (i % 5) * 0.11)
                ctx.fillRect(x, y, i % 3 === 0 ? 1.6 : 1, 1.3)
            }
        }
    }

    Rectangle {
        x: parent.width * 0.735 - width / 2
        y: parent.height * (0.445 + 0.3 * scene.progress) - height / 2
        width: Math.min(parent.width * 0.18, parent.height * 0.31)
        height: width
        radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0; color: "#fff2bf" }
            GradientStop { position: 1; color: "#ff926d" }
        }
    }

    Canvas {
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.scale(width / 1000, height / 500)
            function ridge(color, points) {
                ctx.fillStyle = color
                ctx.beginPath()
                ctx.moveTo(0, 500)
                for (let i = 0; i < points.length; i += 2)
                    ctx.lineTo(points[i], points[i+1])
                ctx.lineTo(1000, 500)
                ctx.closePath()
                ctx.fill()
            }
            ridge("#895879", [0,150, 182,246, 317,202, 405,234, 482,191, 518,224,
                551,217, 647,276, 703,262, 762,286, 852,205, 871,213, 925,155, 1000,197])
            ridge("#543f64", [0,212, 90,233, 178,199, 300,271, 395,227, 480,260,
                521,250, 592,295, 665,306, 743,332, 825,282, 907,253, 1000,206])
            ridge("#322e50", [0,110, 117,192, 196,213, 262,252, 347,261, 485,314,
                617,347, 769,350, 876,315, 943,282, 1000,276])
            const water = ctx.createLinearGradient(0, 350, 0, 500)
            water.addColorStop(0, "#bd7580")
            water.addColorStop(0.35, "#644f72")
            water.addColorStop(1, "#262942")
            ctx.fillStyle = water
            ctx.fillRect(0, 350, 1000, 150)
            for (let i = 0; i < 55; ++i) {
                const span = 8 + (i * 17 % 42) + i * 0.45
                ctx.fillStyle = Qt.rgba(1, 0.72, 0.54, (1 - i / 55) * 0.52)
                ctx.fillRect(735 - span / 2 + Math.sin(i * 14) * i * 0.6,
                             351 + i * 2.6, span, 1.2)
            }
            ridge("#1e213d", [0,245, 100,271, 250,296, 384,342, 571,369,
                364,384, 0,417, 0,500, 1000,500, 1000,387, 825,375, 920,348, 1000,312])
            ridge("#141828", [0,347, 120,376, 245,391, 340,427, 489,454, 555,500,
                810,500, 909,456, 1000,431])
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#0b1032"
        opacity: scene.progress * 0.58
    }
}

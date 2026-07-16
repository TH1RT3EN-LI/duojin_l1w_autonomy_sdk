import QtQuick

Canvas {
    id: root

    property string kind: "overview"
    property color iconColor: "#1D1D1F"
    property real lineWidth: 1.7

    implicitWidth: 20
    implicitHeight: 20

    onKindChanged: requestPaint()
    onIconColorChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        ctx.strokeStyle = iconColor
        ctx.fillStyle = iconColor
        ctx.lineWidth = lineWidth
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        if (kind === "overview") {
            const size = 6
            const gap = 3
            for (let row = 0; row < 2; ++row) {
                for (let column = 0; column < 2; ++column) {
                    ctx.beginPath()
                    ctx.roundedRect(2 + column * (size + gap), 2 + row * (size + gap), size, size, 1.5, 1.5)
                    ctx.stroke()
                }
            }
        } else if (kind === "camera") {
            ctx.beginPath()
            ctx.roundedRect(2, 5, 16, 11, 2, 2)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(10, 10.5, 3.1, 0, Math.PI * 2)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(6, 5)
            ctx.lineTo(7.4, 3.3)
            ctx.lineTo(12.6, 3.3)
            ctx.lineTo(14, 5)
            ctx.stroke()
        } else if (kind === "control") {
            ctx.beginPath()
            ctx.arc(10, 10, 7.2, 0, Math.PI * 2)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(10, 5)
            ctx.lineTo(10, 15)
            ctx.moveTo(5, 10)
            ctx.lineTo(15, 10)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(10, 10, 1.5, 0, Math.PI * 2)
            ctx.fill()
        } else if (kind === "status") {
            ctx.beginPath()
            ctx.moveTo(2, 12)
            ctx.lineTo(5.5, 12)
            ctx.lineTo(7.4, 6)
            ctx.lineTo(10.3, 15)
            ctx.lineTo(12.4, 9)
            ctx.lineTo(14, 12)
            ctx.lineTo(18, 12)
            ctx.stroke()
        } else if (kind === "settings") {
            ctx.beginPath()
            ctx.arc(10, 10, 3, 0, Math.PI * 2)
            ctx.stroke()
            for (let i = 0; i < 8; ++i) {
                const angle = i * Math.PI / 4
                ctx.beginPath()
                ctx.moveTo(10 + Math.cos(angle) * 5, 10 + Math.sin(angle) * 5)
                ctx.lineTo(10 + Math.cos(angle) * 8, 10 + Math.sin(angle) * 8)
                ctx.stroke()
            }
        } else if (kind === "sun") {
            ctx.beginPath()
            ctx.arc(10, 10, 3.4, 0, Math.PI * 2)
            ctx.stroke()
            for (let ray = 0; ray < 8; ++ray) {
                const rayAngle = ray * Math.PI / 4
                ctx.beginPath()
                ctx.moveTo(10 + Math.cos(rayAngle) * 5.5, 10 + Math.sin(rayAngle) * 5.5)
                ctx.lineTo(10 + Math.cos(rayAngle) * 7.5, 10 + Math.sin(rayAngle) * 7.5)
                ctx.stroke()
            }
        } else if (kind === "moon") {
            ctx.beginPath()
            ctx.arc(9, 9, 6.5, -1.2, 1.55)
            ctx.arc(12, 8, 5.4, 1.95, -1.55, true)
            ctx.closePath()
            ctx.fill()
        } else if (kind === "arrow-up" || kind === "arrow-down"
                   || kind === "arrow-left" || kind === "arrow-right") {
            let rotation = 0
            if (kind === "arrow-right") rotation = Math.PI / 2
            if (kind === "arrow-down") rotation = Math.PI
            if (kind === "arrow-left") rotation = -Math.PI / 2
            ctx.save()
            ctx.translate(10, 10)
            ctx.rotate(rotation)
            ctx.beginPath()
            ctx.moveTo(-4, 1)
            ctx.lineTo(0, -3)
            ctx.lineTo(4, 1)
            ctx.moveTo(0, -3)
            ctx.lineTo(0, 5)
            ctx.stroke()
            ctx.restore()
        } else if (kind === "rotate-left" || kind === "rotate-right") {
            const direction = kind === "rotate-left" ? -1 : 1
            ctx.beginPath()
            ctx.arc(10, 10, 5.7, direction > 0 ? -2.5 : -0.65,
                    direction > 0 ? 1.7 : -4.85, direction < 0)
            ctx.stroke()
            ctx.beginPath()
            if (direction > 0) {
                ctx.moveTo(15.5, 11.3)
                ctx.lineTo(16.3, 15)
                ctx.lineTo(12.7, 14.2)
            } else {
                ctx.moveTo(4.5, 11.3)
                ctx.lineTo(3.7, 15)
                ctx.lineTo(7.3, 14.2)
            }
            ctx.stroke()
        }
    }
}


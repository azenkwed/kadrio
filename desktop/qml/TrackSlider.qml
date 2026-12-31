import QtQuick
import QtQuick.Controls.Basic

Slider {
    id: slider

    implicitHeight: 28
    padding: 6
    background: Rectangle {
        // Qt maps pointer positions to the handle centre, including at the ends.
        x: slider.leftPadding + slider.handle.width / 2
        y: (slider.height - height) / 2
        width: Math.max(0, slider.availableWidth - slider.handle.width)
        height: 4
        radius: 2
        color: Theme.colors.track

        Rectangle {
            width: slider.visualPosition * parent.width
            height: parent.height
            radius: parent.radius
            color: Theme.colors.accent
        }
    }
    handle: Rectangle {
        x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
        y: (slider.height - height) / 2
        width: 12
        height: 12
        radius: 6
        color: slider.pressed || slider.visualFocus ? Theme.colors.text : Theme.colors.accent
        scale: slider.hovered || slider.visualFocus ? 1.3 : 1
        visible: slider.enabled
    }
}

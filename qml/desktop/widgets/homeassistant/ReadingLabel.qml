import QtQuick
import "../../controls"

PanelLabel {
    color: Theme.ink
    font.pixelSize: Theme.fontReading
    font.weight: Font.DemiBold
    font.features: ({"tnum": 1})
    Accessible.name: text
    fontSizeMode: Text.HorizontalFit
    minimumPixelSize: Theme.fontSection
    maximumLineCount: 1
    elide: Text.ElideRight
    wrapMode: Text.NoWrap
}

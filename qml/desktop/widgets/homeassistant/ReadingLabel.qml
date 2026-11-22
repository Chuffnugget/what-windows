import QtQuick
import "../../controls"

PanelLabel {
    color: Theme.ink
    font.pixelSize: Theme.fontReading
    font.weight: Font.DemiBold
    fontSizeMode: Text.HorizontalFit
    minimumPixelSize: Theme.fontSection
    maximumLineCount: 1
    elide: Text.ElideRight
    wrapMode: Text.NoWrap
}

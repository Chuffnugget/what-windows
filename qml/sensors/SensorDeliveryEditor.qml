pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../controls"

ColumnLayout {
    id: delivery

    required property var controller
    required property string readingId
    required property string unit
    required property bool fast
    signal opened()

    property bool ready: false
    property bool editing: false
    property var saved: ({})
    readonly property int intervalMs: saved.intervalMs ?? 0
    readonly property double threshold: saved.threshold ?? -1
    readonly property int maxWaitMs: saved.maxWaitMs ?? -1
    readonly property bool overridden: intervalMs > 0 || threshold >= 0 || maxWaitMs >= 0
    readonly property string summary: {
        const rate = saved.effectiveIntervalMs;
        const minimum = saved.effectiveThreshold;
        const wait = saved.effectiveMaxWaitMs;
        if (rate === undefined)
            return qsTr("Update settings unavailable");
        const timing = !rate ? qsTr("Immediate") : fast ? qsTr("Fast · %1 s").arg(rate / 1000)
                                                        : qsTr("Interval %1 s").arg(rate / 1000);
        if (!(minimum > 0))
            return timing + qsTr(" · No minimum change");
        return timing + qsTr(" · Minimum change %1").arg(String(minimum) + (unit ? " " + unit : ""))
            + (wait > 0 ? qsTr(" · Max wait %1 s").arg(wait / 1000) : qsTr(" · No time limit"));
    }

    spacing: Theme.spaceS

    function refresh() {
        if (ready && readingId)
            saved = controller.sensorDelivery(readingId);
    }

    Component.onCompleted: {
        ready = true;
        refresh();
    }
    onReadingIdChanged: {
        editing = false;
        refresh();
    }
    onFastChanged: refresh()
    Connections {
        target: delivery.controller
        function onDeliveryChanged() { delivery.refresh(); }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spaceS
        BrowserButton {
            objectName: "sensorDeliveryToggle"
            enabled: delivery.saved.effectiveIntervalMs !== undefined
            selected: delivery.editing || delivery.overridden
            text: delivery.editing ? qsTr("Close") : delivery.overridden ? qsTr("Custom updates") : qsTr("Sensor updates")
            help: qsTr("Set how often this reading is sent to Home Assistant.")
            onClicked: {
                delivery.editing = !delivery.editing;
                if (delivery.editing)
                    delivery.opened();
            }
        }

        HintLabel {
            objectName: "sensorDeliverySummary"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            wrapMode: Text.Wrap
            color: Theme.secondary
            text: delivery.summary
        }
    }

    // Only instantiate inputs on demand. Closing the editor discards its draft.
    Loader {
        Layout.fillWidth: true
        visible: active
        active: delivery.editing
        sourceComponent: ColumnLayout {
            id: form

            readonly property int intervalMs: duration(interval.text, 0)
            readonly property double threshold: minimum.text.trim() === "" ? -1 : numeric(minimum.text)
            readonly property int maxWaitMs: duration(wait.text, -1)
            readonly property string error: {
                if (intervalMs < 0)
                    return qsTr("Enter an interval from 0.05 to 3,600 seconds.");
                if (!Number.isFinite(threshold) || threshold < -1 || threshold > 1e12)
                    return qsTr("Enter a minimum change between 0 and 1 trillion.");
                if (maxWaitMs < -1)
                    return qsTr("Enter a maximum wait from 0.05 to 3,600 seconds, or 0 for no limit.");
                return "";
            }
            readonly property bool modified: intervalMs !== delivery.intervalMs || threshold !== delivery.threshold
                || maxWaitMs !== delivery.maxWaitMs
            property bool rejected: false

            function numeric(text) {
                const value = text.trim().replace(",", ".");
                return /^(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/.test(value) ? Number(value) : NaN;
            }
            function duration(text, inherit) {
                if (!text.trim()) return inherit;
                const seconds = numeric(text);
                if (seconds === 0 && inherit === -1) return 0;
                const ms = Math.round(seconds * 1000);
                return seconds >= 0.05 && seconds <= 3600 && seconds === ms / 1000 ? ms : -2;
            }
            function save(intervalMs, threshold, waitMs) {
                rejected = !delivery.controller.setSensorDelivery(delivery.readingId, intervalMs, threshold, waitMs);
                if (!rejected) {
                    delivery.refresh();
                    delivery.editing = false;
                }
            }

            spacing: Theme.spaceS
            GridLayout {
                Layout.fillWidth: true
                columns: width >= 480 ? 3 : 1
                columnSpacing: Theme.spaceM
                rowSpacing: Theme.spaceXs

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 148
                    spacing: Theme.spaceXs
                    HintLabel { text: qsTr("Interval (s)") }
                    InputField {
                        id: interval
                        objectName: "sensorDeliveryInterval"
                        Accessible.name: qsTr("Sensor update interval in seconds")
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        compact: true
                        enabled: !delivery.fast
                        placeholderText: qsTr("Automatic")
                        text: delivery.intervalMs > 0 ? String(delivery.intervalMs / 1000) : ""
                        onTextEdited: form.rejected = false
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 148
                    spacing: Theme.spaceXs
                    HintLabel {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        elide: Text.ElideRight
                        text: delivery.unit ? qsTr("Min. change (%1)").arg(delivery.unit) : qsTr("Min. change")
                    }
                    InputField {
                        id: minimum
                        objectName: "sensorDeliveryThreshold"
                        Accessible.name: qsTr("Minimum change")
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        compact: true
                        placeholderText: qsTr("Automatic")
                        text: delivery.threshold >= 0 ? String(delivery.threshold) : ""
                        onTextEdited: form.rejected = false
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 148
                    spacing: Theme.spaceXs
                    HintLabel { text: qsTr("Max wait (s)") }
                    InputField {
                        id: wait
                        objectName: "sensorDeliveryMaxWait"
                        Accessible.name: qsTr("Maximum wait in seconds")
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        compact: true
                        placeholderText: qsTr("Automatic")
                        text: delivery.maxWaitMs >= 0 ? String(delivery.maxWaitMs / 1000) : ""
                        onTextEdited: form.rejected = false
                    }
                }
            }

            HintLabel {
                visible: delivery.fast
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Fast overrides the interval and skips automatic minimum changes. A minimum you set here still applies.")
            }
            HintLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Blank fields follow the preset. Set minimum change to 0 to send even small changes. Set max wait to 0 to wait for the minimum change indefinitely.")
            }
            HintLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: text.length > 0
                color: Theme.warning
                text: form.rejected ? qsTr("Could not save these settings. Check the sensor and try again.") : form.error
            }
            RowLayout {
                ActionButton {
                    objectName: "sensorDeliveryApply"
                    compact: true
                    primary: true
                    text: qsTr("Apply")
                    enabled: form.modified && !form.error
                    onClicked: form.save(form.intervalMs, form.threshold, form.maxWaitMs)
                }
                QuietButton {
                    objectName: "sensorDeliveryReset"
                    compact: true
                    text: qsTr("Use preset")
                    enabled: delivery.overridden
                    onClicked: form.save(0, -1, -1)
                }
            }
        }
    }
}

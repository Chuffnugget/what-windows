pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import "../../controls"
import "../../lovelace"
import "details/Graph.js" as Graph

ColumnLayout {
    id: editor
    required property var settings
    required property var bridge
    signal changed(var graph)
    readonly property var config: settings.graph || ({})
    readonly property var display: settings.display || ({})
    readonly property var rows: Graph.inputs(config, display.entityId || "")
    readonly property bool enabledGraph: !!display.entityId
    readonly property int primaryCount: enabledGraph ? 1 : 0
    readonly property string graphKey: JSON.stringify(config)
    readonly property string side: axis.currentIndex === 1 ? "secondary" : "primary"
    readonly property string suffix: side === "secondary" ? "_secondary" : ""
    readonly property var bounds: Graph.axisOptions(config, side, axis.currentIndex)
    property string error: ""
    property string widgetId: ""
    onWidgetIdChanged: { advanced.checked = false; error = ""; }
    onGraphKeyChanged: if (advanced?.checked) advanced.checked = false
    onSideChanged: error = ""
    spacing: Theme.spaceS

    function update(fields) {
        error = "";
        changed(Object.assign({}, config, fields));
    }
    function setGraphType(type) {
        if (config.show?.graph !== undefined) update({show:Object.assign({}, config.show, {graph:type})});
        else if (config.chart_type !== undefined) update({chart_type:type});
        else update({graph:type});
    }
    function setLegend(value) {
        if (config.show?.legend !== undefined) update({show:Object.assign({}, config.show, {legend:value})});
        else update({show_legend:value});
    }
    function setBound(name, text) {
        const token = text.trim();
        const soft = token.startsWith("~");
        const number = soft ? token.slice(1).trim() : token;
        if (token && (!number || !Number.isFinite(Number(number)))) {
            error = qsTr("Enter a number, a soft limit such as ~100 or leave the field blank.");
            return false;
        }
        const next = Object.assign({}, config);
        const key = name + suffix;
        const value = soft ? "~" + number : Number(number);
        // Update the same option the plot uses. Clearing it must not reveal
        // an older top-level value underneath the nested override.
        if (config.y_axis?.[side]?.[name] !== undefined) {
            next.y_axis = Object.assign({}, config.y_axis);
            const nested = next.y_axis[side] = Object.assign({}, config.y_axis[side]);
            if (token) nested[name] = value;
            else delete nested[name];
            delete next[key];
        } else if (token) next[key] = value;
        else delete next[key];
        const limits = Graph.axisOptions(next, side, axis.currentIndex);
        if (Number(limits.lower) >= Number(limits.upper)) {
            error = qsTr("Each lower graph bound must be below the corresponding upper bound.");
            return false;
        }
        error = "";
        if (JSON.stringify(next) !== graphKey) changed(next);
        return true;
    }
    function editRow(i, fields) {
        if (i < 0 || i >= rows.length) return;
        if (i < primaryCount) {
            if (fields === null) return;
            const primary = Object.assign({}, rows[0], fields);
            delete primary.entity;
            update({primary});
        } else {
            const extra = Graph.list(config.entities);
            const index = i - primaryCount;
            if (fields === null) extra.splice(index, 1);
            else extra[index] = Object.assign({}, rows[i], fields);
            update({entities: extra});
        }
    }
    function addSeries(site, row) {
        if (site.id !== display.installationId) {
            error = qsTr("Choose a reading from the same Home Assistant installation.");
            return;
        }
        if (rows.some(e => e.entity === row.entity_id)) {
            error = qsTr("This reading is already on the graph.");
            return;
        }
        if (!enabledGraph || rows.length >= 16) return;
        error = "";
        update({entities:Graph.list(config.entities).concat([{entity:row.entity_id, name:row.name || row.entity_id}])});
    }

    PanelLabel {
        text: qsTr("History graph")
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.ink
    }
    RowLayout {
        enabled: !advanced.checked
        Layout.fillWidth: true
        ChoiceBox {
            objectName: "graphWindow"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            readonly property var hours: [0.25, 1, 3, 6, 12, 24, 168, 720]
            model: [qsTr("15 minutes"), qsTr("1 hour"), qsTr("3 hours"), qsTr("6 hours"), qsTr("12 hours"),
                qsTr("24 hours"), qsTr("7 days · stats"), qsTr("30 days · stats")]
            currentIndex: hours.indexOf(editor.config.hours_to_show ?? 1)
            displayText: currentIndex < 0 ? qsTr("%1 h").arg(editor.config.hours_to_show) : currentText
            Accessible.name: qsTr("History window")
            onActivated: i => editor.update({hours_to_show: hours[i]})
        }
        ChoiceBox {
            objectName: "graphType"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            model: [qsTr("Line"), qsTr("Bar")]
            currentIndex: ["bar", "column", "bar-stack", "scatter-bar"].includes(
                editor.config.show?.graph ?? editor.config.chart_type ?? editor.config.graph) ? 1 : 0
            Accessible.name: qsTr("Chart type")
            onActivated: i => editor.setGraphType(i === 1 ? "bar" : "line")
        }
    }
    RowLayout {
        enabled: !advanced.checked
        Layout.fillWidth: true
        PanelLabel { Layout.fillWidth: true; text: qsTr("Points per hour") }
        InputField {
            Layout.preferredWidth: 70
            text: String(editor.config.points_per_hour ?? 120)
            Accessible.name: qsTr("Points per hour")
            validator: DoubleValidator { bottom: 0.01; top: 720; locale: "C"; decimals: 2 }
            onEditingFinished: {
                if (acceptableInput) editor.update({points_per_hour:Number(text)});
                else text = Qt.binding(() => String(editor.config.points_per_hour ?? 120));
            }
        }
        ChoiceBox {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            readonly property var functions: ["avg", "min", "max", "last", "first", "sum", "median", "delta", "diff", "raw"]
            model: [qsTr("Average"), qsTr("Min"), qsTr("Max"), qsTr("Last"), qsTr("First"), qsTr("Sum"),
                qsTr("Median"), qsTr("Range"), qsTr("Change"), qsTr("Raw")]
            Accessible.name: qsTr("Group points by")
            currentIndex: functions.indexOf(editor.config.aggregate_func ?? "avg")
            onActivated: i => editor.update({aggregate_func:functions[i]})
        }
    }
    RowLayout {
        enabled: !advanced.checked
        Layout.fillWidth: true
        ChoiceBox {
            id: axis
            objectName: "graphBoundSide"
            Layout.fillWidth: true
            Layout.minimumWidth: 50
            model: [qsTr("Left"), qsTr("Right")]
            Accessible.name: qsTr("Axis limits")
        }
        Repeater {
            model: ["lower_bound", "upper_bound"]
            delegate: InputField {
                id: limit
                required property string modelData
                required property int index
                readonly property string key: modelData + editor.suffix
                readonly property string saved: String((index ? editor.bounds.upper : editor.bounds.lower) ?? "")
                Layout.fillWidth: true
                Layout.minimumWidth: 55
                objectName: "graphBound-" + key
                placeholderText: index ? qsTr("Max") : qsTr("Min")
                Accessible.name: axis.currentText + " " + placeholderText
                text: saved
                onEditingFinished: {
                    if (text !== saved && !editor.setBound(modelData, text))
                        text = Qt.binding(() => limit.saved);
                }
            }
        }
    }
    PanelLabel { visible: !!editor.error; Layout.fillWidth: true; color: Theme.warning; text: editor.error }
    RowLayout {
        enabled: !advanced.checked
        Layout.fillWidth: true
        OptionCheckBox {
            text: qsTr("Smooth lines")
            checked: !!editor.config.smoothing
            onClicked: editor.update({smoothing:checked})
        }
        OptionCheckBox {
            text: qsTr("Legend")
            objectName: "graphLegend"
            checked: editor.config.show?.legend ?? editor.config.show_legend ?? editor.config.showlegend
                ?? editor.config.show_names ?? (!editor.config.hide_legend && editor.rows.length > 1)
            onClicked: editor.setLegend(checked)
        }
    }
    PanelLabel {
        Layout.fillWidth: true
        text: qsTr("Auto groups readings by unit. Choose Left or Right to set an axis yourself.")
    }
    Repeater {
        model: editor.rows.length
        delegate: ColumnLayout {
            id: line
            required property int index
            enabled: !advanced.checked
            readonly property var series: editor.rows[index] || ({})
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: Theme.spaceXs
            PanelLabel {
                Layout.fillWidth: true
                text: line.series.entity || ""
                elide: Text.ElideMiddle
                maximumLineCount: 1
            }
            RowLayout {
                Layout.fillWidth: true
                InputField {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: Graph.text(line.series.name)
                    placeholderText: qsTr("Series name")
                    Accessible.name: placeholderText
                    onEditingFinished: if (text !== Graph.text(line.series.name)) editor.editRow(line.index, {name:text})
                }
                ChoiceBox {
                    objectName: "graphAxis" + line.index
                    Layout.preferredWidth: 92
                    model: [qsTr("Auto"), qsTr("Left"), qsTr("Right")]
                    Accessible.name: qsTr("Vertical axis for %1").arg(line.series.entity || "")
                    currentIndex: line.series.y_axis === "secondary" ? 2 : line.series.y_axis === "primary" ? 1 : 0
                    onActivated: i => editor.editRow(line.index, {y_axis:["","primary","secondary"][i]})
                }
                QuietButton {
                    visible: line.index >= editor.primaryCount
                    text: qsTr("Remove")
                    onClicked: editor.editRow(line.index, null)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Rectangle {
                    implicitHeight: 16
                    implicitWidth: 16
                    radius: 8
                    color: Graph.colour(line.series.color, Theme.accent)
                }
                InputField {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    placeholderText: qsTr("Auto colour")
                    Accessible.name: qsTr("Series colour in hex")
                    text: line.series.color || ""
                    maximumLength: 7
                    onEditingFinished: {
                        if (text === (line.series.color || "")) return;
                        const colour = Graph.colour(text, "");
                        if (!text || colour) editor.editRow(line.index, {color:colour});
                        else text = Qt.binding(() => line.series.color || "");
                    }
                }
                OptionCheckBox {
                    text: qsTr("Fill")
                    checked: ![false, "none"].includes(line.series.show_fill ?? line.series.fill
                        ?? editor.config.show?.fill ?? (editor.rows.length === 1))
                    onClicked: editor.editRow(line.index, {show_fill:checked})
                }
                OptionCheckBox {
                    text: qsTr("State")
                    enabled: editor.config.show?.state !== false
                    checked: enabled && line.series.show_state !== false
                    onClicked: editor.editRow(line.index, {show_state:checked})
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.separator }
        }
    }
    ActionButton {
        objectName: "graphAddSeries"
        text: qsTr("Add series")
        glyph: "add"
        enabled: !advanced.checked && editor.enabledGraph && editor.rows.length < 16
        onClicked: picker.open()
    }
    QuietButton {
        id: advanced
        objectName: "graphAdvanced"
        checkable: true
        text: checked ? qsTr("Hide advanced options") : qsTr("Advanced options")
    }
    Loader {
        active: advanced.checked
        visible: active
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        sourceComponent: ColumnLayout {
            id: options
            property var draft: editor.config
            property string validation: ""
            CardOptions {
                id: fields
                Layout.fillWidth: true
                document: options.draft
                skip: ["type", "series", "slots", "entity"]
                cardType: "what-history"
                onEdited: updated => { options.draft = updated; options.validation = ""; }
            }
            PanelLabel {
                Layout.fillWidth: true
                color: Theme.warning
                text: options.validation
                visible: !!text
            }
            RowLayout {
                ActionButton {
                    text: qsTr("Apply options")
                    objectName: "graphApplyOptions"
                    enabled: !fields.invalid
                    onClicked: {
                        if (!fields.commit()) return;
                        const widget = {kind:"HaGraph", idKey:editor.widgetId, title:"", posX:0, posY:0, w:320, h:240,
                                        settings:{graph:options.draft}};
                        options.validation = backendManager.parseWidgetYaml(backendManager.widgetYaml(widget)).error || "";
                        if (options.validation) return;
                        const graph = options.draft;
                        advanced.checked = false;
                        editor.changed(graph);
                    }
                }
                QuietButton { text: qsTr("Cancel"); onClicked: advanced.checked = false }
            }
        }
    }
    EntityBrowserDialog {
        id: picker
        bridge: editor.bridge
        heading: qsTr("Add a series")
        kind: "graph"
        initialInstallation: editor.display.installationId || ""
        onChosen: (site, row) => {
            close();
            editor.addSeries(site, row);
        }
    }
}

import QtQuick
import "TemplateFields.js" as Templates

Item {
    id: group
    visible: false
    required property var bridge
    required property var settings
    required property string nameSource
    required property string kind
    required property bool watching
    readonly property string homeId: Templates.home(settings, bridge?.defaultInstallationId)
    property int revision: 0
    readonly property var keys: Templates.fields(kind).filter(k => Templates.expression(k === "name" ? nameSource : settings[k]))
    ListModel { id: tracked }
    function syncFields() {
        for (let i = tracked.count - 1; i >= 0; --i)
            if (!keys.includes(tracked.get(i).fieldName)) tracked.remove(i);
        for (const key of keys)
            if (fieldIndex(key) < 0) tracked.append({fieldName: key});
    }
    function fieldIndex(key) {
        for (let i = 0; i < tracked.count; ++i)
            if (tracked.get(i).fieldName === key) return i;
        return -1;
    }
    Component.onCompleted: syncFields()
    onKeysChanged: if (tracked) syncFields()
    Instantiator {
        id: watches
        model: tracked
        delegate: WidgetTemplateValue {
            required property string fieldName
            field: fieldName
            source: fieldName === "name" ? group.nameSource : String(group.settings[fieldName] ?? "")
            homeId: group.homeId
            bridge: group.bridge
            enabledForWidget: group.watching
            onValueChanged: group.revision++
            onProblemChanged: group.revision++
        }
        onObjectAdded: group.revision++
        onObjectRemoved: group.revision++
    }
    function resolved(key, fallback) {
        const version = revision;
        const index = fieldIndex(key);
        if (index < 0) return fallback;
        const feed = watches.objectAt(index);
        return feed?.value ?? fallback;
    }
    readonly property var values: {
        if (!keys.length) return settings;
        const copy = Object.assign({}, settings);
        for (const key of keys) {
            if (key === "name") continue;
            const value = resolved(key, undefined);
            if (value === undefined) delete copy[key];
            else copy[key] = value;
        }
        return copy;
    }
}

pragma ComponentBehavior: Bound
import QtQuick

// count describes the model. During asynchronous incubation itemAt() may
// still return null and later become valid without a count change. Publish
// complete sets in model order, and drop references before a delegate dies.
Repeater {
    property var readyItems: []

    function collectItems() {
        if (readyItems.length === count || !count || !itemAt(count - 1)) return;
        const items = [];
        for (let i = 0; i < count; ++i) {
            const item = itemAt(i);
            if (!item) return;
            items.push(item);
        }
        readyItems = items;
    }

    onItemAdded: collectItems()
    onItemRemoved: if (readyItems.length) readyItems = []
    onCountChanged: collectItems()
}

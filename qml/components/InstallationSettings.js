.pragma library

// Both editors must detect a changed connection or transport rollback, while
// an automatically assigned colour or duplicate-name prefix can change freely.
function key(row) {
    const broker = row.mqtt || {};
    return JSON.stringify([row.id, row.name, row.type, row.enabled, row.controls, row.url,
        row.allowLan !== false, row.hasPassword === true, row.brokerRevision ?? 0, broker.host, broker.port, broker.tls,
        broker.scope, broker.username, broker.ca, broker.certificate, broker.key]);
}

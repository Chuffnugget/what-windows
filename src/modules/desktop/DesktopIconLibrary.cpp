#include "DesktopIconLibrary.h"
#include <QFile>
#include <QFutureWatcher>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QtConcurrentRun>

namespace {
QString normalize(QString text)
{
    text = text.trimmed().toLower();
    if (text.startsWith(QStringLiteral("mdi:"))) text.remove(0, 4);
    return text;
}
struct Entry { QString id, path, terms; };
struct Catalog {
    QString version;
    QList<Entry> entries;
    QHash<QString, int> indices;
    QSet<QString> excludedIds;
    Catalog()
    {
        QFile file(QStringLiteral(":/what/desktop/mdi/catalog.json"));
        if (!file.open(QIODevice::ReadOnly)) {
            qCritical("Cannot open bundled MDI catalogue");
            return;
        }
        const auto document = QJsonDocument::fromJson(file.readAll()).object();
        QFile provenance(QStringLiteral(":/what/desktop/mdi/provenance.json"));
        if (!provenance.open(QIODevice::ReadOnly)) {
            qCritical("Cannot open bundled MDI exclusion list");
            return;
        }
        for (const auto &id : QJsonDocument::fromJson(provenance.readAll()).object().value("excluded").toArray())
            excludedIds.insert(normalize(id.toString()));
        version = document.value("version").toString();
        const auto icons = document.value("icons").toArray();
        entries.reserve(icons.size());
        for (const auto &value : icons) {
            const auto icon = value.toObject();
            const auto name = icon.value("name").toString();
            QStringList terms{name};
            for (const auto &alias : icon.value("aliases").toArray()) terms.append(alias.toString());
            for (const auto &tag : icon.value("tags").toArray()) terms.append(tag.toString());
            indices.insert(name, entries.size());
            entries.append({QStringLiteral("mdi:") + name, icon.value("path").toString(), terms.join(' ').toLower().replace('-', ' ')});
        }
        for (qsizetype i = 0; i < icons.size(); ++i)
            for (const auto &alias : icons[i].toObject().value("aliases").toArray())
                if (!indices.contains(alias.toString()) && !excludedIds.contains(alias.toString()))
                    indices.insert(alias.toString(), int(i));
    }
};
const Catalog &catalog()
{
    static const Catalog data;
    return data;
}
}

DesktopIconLibrary::DesktopIconLibrary(QObject *parent) : QObject(parent)
{
    // Share one immutable index between every widget and the tray renderer.
    static const auto loaded = QtConcurrent::run([] { (void)catalog(); });
    if (loaded.isFinished()) {
        ready_ = true;
        return;
    }
    auto *watcher = new QFutureWatcher<void>(this);
    connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher] {
        ready_ = true;
        emit readyChanged();
        watcher->deleteLater();
    });
    watcher->setFuture(loaded);
}

int DesktopIconLibrary::count() const { return ready_ ? int(catalog().entries.size()) : 0; }
QString DesktopIconLibrary::version() const { return ready_ ? catalog().version : QString{}; }
QString DesktopIconLibrary::canonicalId(const QString &id) const
{
    if (!ready_) return {};
    const int index = catalog().indices.value(normalize(id), -1);
    return index < 0 ? QString() : catalog().entries[index].id;
}
QString DesktopIconLibrary::pathFor(const QString &id) const
{
    return ready_ ? pathForWorker(id) : QString{};
}
QString DesktopIconLibrary::pathForWorker(const QString &id)
{
    const int index = catalog().indices.value(normalize(id), -1);
    return index < 0 ? QString() : catalog().entries[index].path;
}
QStringList DesktopIconLibrary::search(const QString &query) const
{
    if (!ready_) return {};
    if (query.trimmed().startsWith(QStringLiteral("mdi:"), Qt::CaseInsensitive) && catalog().excludedIds.contains(normalize(query)))
        return {};
    const auto exact = canonicalId(query);
    const auto words = normalize(query).replace('-', ' ').split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QStringList result;
    result.reserve(count());
    if (!exact.isEmpty()) result.append(exact);
    for (const auto &entry : catalog().entries) {
        if (entry.id == exact) continue;
        bool matches = true;
        for (const auto &word : words) {
            if (!entry.terms.contains(word)) { matches = false; break; }
        }
        if (matches) result.append(entry.id);
    }
    return result;
}

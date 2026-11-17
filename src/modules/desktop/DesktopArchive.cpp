#include "DesktopArchive.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QSet>
#include <cmath>

namespace {
bool safeName(const QString &name, int maximumLength) {
    static const QRegularExpression allowed("\\A[A-Za-z0-9 _-]+\\z");
    static const QRegularExpression reserved("^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])$", QRegularExpression::CaseInsensitiveOption);
    return name.size() <= maximumLength && allowed.match(name).hasMatch() &&
           name == name.trimmed() && !reserved.match(name).hasMatch();
}
bool validProfile(const QJsonObject &p) {
    if (p.value("profile").toObject().value("version").toInt() != 1 ||
        !DesktopArchive::validProfileName(p.value("profile").toObject().value("name").toString()) ||
        !p.value("settings").isObject() || !p.value("widgets").isArray() ||
        p.value("widgets").toArray().size() > 512) return false;
    const auto settings = p["settings"].toObject();
    for (const auto &key : settings.keys())
        if (!key.startsWith("ui.") && !key.startsWith("board.")) return false;
    QSet<QString> ids;
    const QSet<QString> kinds{"Performance", "HomeMarker", "JumpLink", "Profiles", "Settings", "GridSettings"};
    for (const auto &value : p["widgets"].toArray()) {
        const auto widget = value.toObject();
        const auto id = widget["idKey"].toVariant().toString();
        if (!safeName(id, 100) || ids.contains(id) || !kinds.contains(widget["kind"].toString())) return false;
        ids.insert(id);
        for (const auto *key : {"posX", "posY", "w", "h"}) {
            const auto v = widget.value(key);
            if (!v.isUndefined() && (!v.isDouble() || !std::isfinite(v.toDouble()) || std::abs(v.toDouble()) > 10000000)) return false;
        }
    }
    const auto state = p["widgetState"].toObject();
    if (state.size() > 512) return false;
    for (auto it = state.begin(); it != state.end(); ++it) {
        const auto value = it.value().toObject();
        if (!ids.contains(it.key()) || !value["collapsed"].isBool() || !value["expandedHeight"].isDouble() ||
            value["expandedHeight"].toDouble() < 0 || value["expandedHeight"].toDouble() > 1600) return false;
    }
    return QJsonDocument(p).toJson(QJsonDocument::Compact).size() <= 4 * 1024 * 1024;
}
QJsonObject readObject(const QString &path, QString &error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { error = file.errorString(); return {}; }
    QJsonParseError parse;
    const auto bytes = file.read(DesktopArchive::maximumBytes + 1);
    const auto document = QJsonDocument::fromJson(bytes, &parse);
    if (bytes.size() > DesktopArchive::maximumBytes || !document.isObject() || parse.error != QJsonParseError::NoError) {
        error = "Invalid or oversized Desktop profile: " + path; return {};
    }
    return document.object();
}
QString writeObject(const QString &path, const QJsonObject &document) {
    const auto bytes = QJsonDocument(document).toJson(QJsonDocument::Indented);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) return file.errorString();
    return {};
}

QJsonObject loadLayout(const QDir &profiles, const QString &name, QSettings &state, QString &error) {
    if (!DesktopArchive::validProfileName(name)) {
        error = QString("Invalid Desktop profile name: %1").arg(name);
        return {};
    }
    auto profile = readObject(profiles.filePath(name + ".yaml"), error);
    if (!error.isEmpty()) return {};
    if (!DesktopArchive::supportedProfileVersion(profile)) {
        error = QString("Desktop profile '%1' has an unsupported version.").arg(name);
        return {};
    }
    // Legacy layouts omitted the metadata or its version. The filename is the local identity.
    auto metadata = profile["profile"].toObject();
    metadata["name"] = name;
    metadata["version"] = 1;
    profile["profile"] = metadata;
    QJsonObject states;
    state.beginGroup("WHAT Desktop/" + name + "/WidgetCard");
    for (const auto &widget : profile["widgets"].toArray()) {
        const auto id = widget.toObject()["idKey"].toVariant().toString();
        if (!safeName(id, 100)) {
            error = QString("Desktop profile '%1' contains an invalid widget ID.").arg(name);
            break;
        }
        states[id] = QJsonObject{{"collapsed", state.value(id + "/collapsed", false).toBool()},
                                 {"expandedHeight", state.value(id + "/expandedHeight", 260).toDouble()}};
    }
    state.endGroup();
    profile["widgetState"] = states;
    if (error.isEmpty() && !validProfile(profile))
        error = QString("Desktop profile '%1' has an invalid or oversized layout.").arg(name);
    return error.isEmpty() ? profile : QJsonObject{};
}
}

bool DesktopArchive::validProfileName(const QString &name) {
    return safeName(name, maximumProfileNameLength);
}

bool DesktopArchive::supportedProfileVersion(const QJsonObject &document) {
    const auto metadata = document.value("profile");
    const auto version = metadata.toObject().value("version");
    return metadata.isUndefined() || (metadata.isObject() &&
           (version.isUndefined() || (version.isDouble() && version.toDouble() == 1.0)));
}

QJsonObject DesktopArchive::captureProfile(const QString &directory, const QString &name, QString &error) {
    QSettings state(QDir(directory).filePath("widgets.ini"), QSettings::IniFormat);
    state.sync();
    if (state.status() != QSettings::NoError) { error = "Could not read Desktop widget state."; return {}; }
    return loadLayout(QDir(QDir(directory).filePath("profiles")), name, state, error);
}

bool DesktopArchive::valid(const QJsonObject &bundle) {
    if (bundle["version"].toInt() != 1 || !bundle["profiles"].isArray()) return false;
    const auto profiles = bundle["profiles"].toArray();
    if (profiles.size() > 256 || QJsonDocument(bundle).toJson(QJsonDocument::Compact).size() > maximumBytes) return false;
    QSet<QString> names;
    for (const auto &value : profiles) {
        const auto p = value.toObject();
        const auto name = p["profile"].toObject()["name"].toString().toLower();
        if (!validProfile(p) || names.contains(name)) return false;
        names.insert(name);
    }
    return names.contains(bundle["current"].toString().toLower()) && names.contains(bundle["default"].toString().toLower());
}
QJsonObject DesktopArchive::capture(const QString &directory, QString &error) {
    QDir profiles(QDir(directory).filePath("profiles"));
    if (!profiles.exists()) return {};
    QJsonObject globals;
    const auto globalPath = QDir(directory).filePath("global.yaml");
    if (QFile::exists(globalPath)) globals = readObject(globalPath, error);
    if (!error.isEmpty()) return {};
    // QML Settings writes this INI independently of the profile writer.
    QSettings state(QDir(directory).filePath("widgets.ini"), QSettings::IniFormat);
    state.sync();
    if (state.status() != QSettings::NoError) { error = "Could not read Desktop widget state."; return {}; }
    QJsonArray all;
    for (const auto &name : profiles.entryList({"*.yaml"}, QDir::Files, QDir::Name)) {
        const auto profile = loadLayout(profiles, QFileInfo(name).completeBaseName(), state, error);
        if (!error.isEmpty()) return {};
        all.append(profile);
    }
    if (all.isEmpty()) return {};
    const auto settings = globals["settings"].toObject();
    QJsonObject result{{"version", 1}, {"profiles", all},
        {"current", settings.value("profile.current").toString("default")},
        {"default", settings.value("profile.default").toString("default")}};
    if (!valid(result)) { error = "Desktop profiles could not be exported: invalid layout or size limit exceeded."; return {}; }
    return result;
}
QString DesktopArchive::prepare(const QString &directory, const QJsonObject &bundle) {
    if (!valid(bundle)) return "Invalid Desktop archive.";
    // Only called for a fresh staging directory, never an untrusted path from a file.
    if (QFileInfo::exists(directory)) return "Desktop staging directory already exists.";
    if (!QDir().mkpath(QDir(directory).filePath("profiles"))) return "Cannot stage Desktop profiles.";
    QSettings state(QDir(directory).filePath("widgets.ini"), QSettings::IniFormat);
    for (const auto &value : bundle["profiles"].toArray()) {
        auto p = value.toObject();
        const auto name = p["profile"].toObject()["name"].toString();
        const auto states = p.take("widgetState").toObject();
        const auto error = writeObject(QDir(directory).filePath("profiles/" + name + ".yaml"), p);
        if (!error.isEmpty()) return error;
        for (auto it = states.begin(); it != states.end(); ++it) {
            state.beginGroup("WHAT Desktop/" + name + "/WidgetCard/" + it.key());
            state.setValue("collapsed", it.value().toObject()["collapsed"].toBool());
            state.setValue("expandedHeight", it.value().toObject()["expandedHeight"].toDouble());
            state.endGroup();
        }
    }
    state.sync();
    if (state.status() != QSettings::NoError) return "Cannot stage Desktop widget state.";
    return writeObject(QDir(directory).filePath("global.yaml"), {{"settings", QJsonObject{
        {"profile.current", bundle["current"]}, {"profile.default", bundle["default"]}}}});
}
QJsonObject DesktopArchive::readProfile(const QString &path, QString &error) {
    const auto wrapper = readObject(path, error);
    const auto p = wrapper["profile"].toObject();
    if (error.isEmpty() && (wrapper["format"] != "WHAT Desktop profile" || wrapper["version"].toInt() != 1 || !validProfile(p)))
        error = "This is not a supported WHAT Desktop profile.";
    return error.isEmpty() ? p : QJsonObject{};
}
QString DesktopArchive::writeProfile(const QString &path, const QJsonObject &p) {
    if (!validProfile(p)) return "Invalid Desktop profile.";
    return writeObject(path, {{"format", "WHAT Desktop profile"}, {"version", 1}, {"profile", p}});
}

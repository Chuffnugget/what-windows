#include "DesktopArchive.h"
#include <utility>
#include "DesktopLayoutYaml.h"
#include "app/ConfigurationFile.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QSet>

namespace {
struct WidgetCatalogue {
    QVariantList entries;
    QSet<QString> kinds;
    WidgetCatalogue() {
        QFile file(":/what/desktop/widgets/catalog.json");
        if (!file.open(QIODevice::ReadOnly)) {
            qCritical("Could not load the built-in Desktop widget catalogue");
            return;
        }
        entries = QJsonDocument::fromJson(file.readAll()).array().toVariantList();
        for (const auto &entry : entries)
            kinds.insert(entry.toMap().value("kind").toString());
    }
};
const WidgetCatalogue &catalogue() {
    static const WidgetCatalogue data;
    return data;
}

bool validBindings(const QJsonObject &settings) {
    for (const auto *key : {"action", "display", "templateHome"}) {
        const auto value = settings.value(key);
        if (value.isUndefined()) continue;
        if (!value.isObject()) return false;
        const auto binding = value.toObject();
        for (const auto *field : {"installationId", "installationName", "sourceSlot", "sourceName",
                                  "entityId", "registryId", "service", "variant", "field", "attribute"}) {
            const auto v = binding.value(field);
            if (!v.isUndefined() && !v.isString()) return false;
            if (v.toString().size() > 512) {
                // HA scripts expose up to 24 variable names, each up to 64
                // characters. The stored variant joins them with commas.
                static const QRegularExpression scriptVariant(
                    QStringLiteral("\\A[A-Za-z_][A-Za-z_0-9]{0,63}(?:,[A-Za-z_][A-Za-z_0-9]{0,63}){0,23}\\z"));
                const auto service = binding["service"].toString();
                if (QLatin1StringView(key) != "action" || QLatin1StringView(field) != "variant" ||
                    !service.startsWith("script.") || service != binding["entityId"].toString() ||
                    !scriptVariant.match(v.toString()).hasMatch()) return false;
            }
            if (QLatin1StringView(field) != "installationName" && QLatin1StringView(field) != "sourceName"
                && (v.toString().contains("{{") || v.toString().contains("{%") || v.toString().contains("{#")))
                return false;
        }
        if (binding.contains("reviewRequired") && !binding["reviewRequired"].isBool()) return false;
        if (binding.contains("data") && !binding["data"].isObject()) return false;
    }
    return true;
}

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
        p.value("widgets").toArray().size() > DesktopArchive::maximumWidgets) return false;
    const auto settings = p["settings"].toObject();
    for (const auto &key : settings.keys())
        if (!key.startsWith("ui.") && !key.startsWith("board.")) return false;
    QSet<QString> ids;
    auto state = p["widgetState"].toObject();
    static const QRegularExpression kindIdentifier("\\A[A-Za-z][A-Za-z0-9_.-]{0,79}\\z");
    for (const auto &value : p["widgets"].toArray()) {
        const auto widget = value.toObject();
        const auto id = widget["idKey"].toVariant().toString();
        const auto kind = widget["kind"].toString();
        // Unrecognised kinds are retained as inert placeholders. Only shipped registry entries
        // can supply executable widget views or editors.
        if (!DesktopArchive::validWidgetId(id) || ids.contains(id) || !kindIdentifier.match(kind).hasMatch()) return false;
        if (!DesktopArchive::validWidgetBindings(kind, widget["settings"].toObject())) return false;
        if (widget.contains("state")) state[id] = widget["state"];
        ids.insert(id);
        // Legacy archives contain model roles. Validate their conversion with
        // the same size, position and title rules used to reopen local layouts.
        QString error;
        DesktopLayoutYaml::decodeWidget(DesktopLayoutYaml::widgetDocument(widget), error, true);
        if (!error.isEmpty()) return false;
    }
    if (state.size() > DesktopArchive::maximumWidgets) return false;
    for (auto it = state.begin(); it != state.end(); ++it) {
        const auto value = it.value().toObject();
        if (!ids.contains(it.key()) || !value["collapsed"].isBool() || !value["expandedHeight"].isDouble() ||
            value["expandedHeight"].toDouble() < 0 || value["expandedHeight"].toDouble() > 1600) return false;
    }
    // Size depends on the destination. Portable export removes private action
    // arguments, while a full backup preserves them for local restoration.
    return true;
}

// Only the local board and local profile copies can retain document links.
// A protected reference is reusable on the original account, and the card
// title normally names the file. Keep the rest of the layout intact.
QJsonObject unlinkDocuments(QJsonObject profile) {
    auto widgets = profile["widgets"].toArray();
    for (qsizetype index = 0; index < widgets.size(); ++index) {
        auto widget = widgets.at(index).toObject();
        auto settings = widget.value("settings").toObject();
        if (!settings.contains("documentRef")) continue;
        settings.remove("documentRef");
        settings.remove("documentTitleTemplate");
        if (widget.value("kind") != "Document") {
            settings.remove("documentPage");
            settings.remove("documentScale");
            settings.remove("documentText");
        }
        widget["settings"] = settings;
        // Older builds allowed a subtype edit to leave the original filename.
        widget["title"] = "Document";
        widgets[index] = widget;
    }
    profile["widgets"] = widgets;
    return profile;
}

// Share layouts using file-local installation slots. Identically named houses still get
// separate slots. Treat hand-authored files containing local IDs exactly like exports.
QJsonObject portableBindings(QJsonObject profile) {
    profile = unlinkDocuments(std::move(profile));
    QHash<QString, QString> slotsBySource;
    auto widgets = profile["widgets"].toArray();
    for (qsizetype index = 0; index < widgets.size(); ++index) {
        auto widget = widgets[index].toObject();
        const auto kind = widget["kind"].toString();
        const bool displayCanControl = kind == "HaLight" || kind == "HaEntity" || kind == "HaLovelace";
        auto settings = widget["settings"].toObject();
        bool changed = false;
        for (const auto *role : {"display", "action", "templateHome"}) {
            if (!settings.value(role).isObject()) continue;
            auto binding = settings.value(role).toObject();
            if (QLatin1StringView(role) == "action" && binding.isEmpty() && displayCanControl) {
                settings.remove(role);
                changed = true;
                continue;
            }
            // A future widget may use these property names for unrelated presentation data.
            if (!widget["kind"].toString().startsWith("Ha") && !binding.contains("installationId") &&
                !binding.contains("sourceSlot")) continue;
            const auto localId = binding.take("installationId").toString();
            const auto oldSlot = binding.take("sourceSlot").toString();
            const auto localName = binding.take("installationName").toString();
            const auto oldName = binding.take("sourceName").toString();
            const auto name = localName.isEmpty() ? oldName : localName;
            if (!localId.isEmpty() || !oldSlot.isEmpty()) {
                const QString source = localId.isEmpty() ? "slot:" + oldSlot : "id:" + localId;
                if (!slotsBySource.contains(source))
                    slotsBySource.insert(source, QString("home-%1").arg(slotsBySource.size() + 1));
                binding["sourceSlot"] = slotsBySource.value(source);
                binding["sourceName"] = name.left(512);
            }
            binding.remove("registryId");
            if (QLatin1StringView(role) == "action") {
                binding.remove("data"); // Script parameters can include private text and codes.
                binding["reviewRequired"] = true;
            } else if (displayCanControl && QLatin1StringView(role) == "display") {
                // Re-selecting the entity confirms the control target on its remapped home.
                binding["reviewRequired"] = true;
            }
            settings[role] = binding;
            changed = true;
        }
        if (changed) {
            widget["settings"] = settings;
            widgets[index] = widget;
        }
    }
    profile["widgets"] = widgets;
    return profile;
}
QJsonObject readObject(const QString &path, QString &error) {
    QFile file(path);
    QByteArray bytes;
    error = ConfigurationFile::readComplete(file, bytes, DesktopArchive::maximumBytes);
    if (!error.isEmpty()) return {};
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(bytes, &parse);
    if (!document.isObject() || parse.error != QJsonParseError::NoError) {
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
    auto profile = DesktopLayoutYaml::readLocalProfile(profiles.filePath(name + ".yaml"), error);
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
    profile["widgetState"] = DesktopArchive::widgetStates(profile, name, state, true);
    if (error.isEmpty() && !validProfile(profile))
        error = QString("Desktop profile '%1' has an invalid or oversized layout.").arg(name);
    return error.isEmpty() ? profile : QJsonObject{};
}
}

bool DesktopArchive::validProfileName(const QString &name) {
    return safeName(name, maximumProfileNameLength);
}
bool DesktopArchive::validWidgetBindings(const QString &kind, const QJsonObject &settings) {
    if (settings.contains("templateHome") && !validBindings({{"templateHome", settings["templateHome"]}}))
        return false;
    return !kind.startsWith("Ha") || !catalogue().kinds.contains(kind) || validBindings(settings);
}

QJsonObject DesktopArchive::widgetStates(const QJsonObject &profile, const QString &name,
                                         QSettings &legacy, bool includeDefaults) {
    auto states = profile["widgetState"].toObject();
    legacy.beginGroup("WHAT Desktop/" + name + "/WidgetCard");
    for (const auto &entry : profile["widgets"].toArray()) {
        const auto widget = entry.toObject();
        const auto id = widget["idKey"].toVariant().toString();
        if (!validWidgetId(id) || states.contains(id)) continue;
        if (includeDefaults || legacy.contains(id + "/collapsed") || legacy.contains(id + "/expandedHeight"))
            states[id] = QJsonObject{{"collapsed", legacy.value(id + "/collapsed", false).toBool()},
                {"expandedHeight", legacy.value(id + "/expandedHeight", widget["h"].toDouble(260)).toDouble()}};
    }
    legacy.endGroup();
    return states;
}
bool DesktopArchive::validWidgetId(const QString &id) { return safeName(id, 100); }
QVariantList DesktopArchive::widgetCatalogue() { return catalogue().entries; }

QVariantList DesktopArchive::importSources(const QJsonObject &profile) {
    QVariantList sources;
    QHash<QString, qsizetype> lookup;
    for (const auto &item : profile["widgets"].toArray()) {
        const auto widget = item.toObject();
        for (const auto *role : {"display", "action", "templateHome"}) {
            const auto binding = widget["settings"].toObject().value(role).toObject();
            const auto slot = binding.value("sourceSlot").toString();
            if (slot.isEmpty()) continue;
            if (!lookup.contains(slot)) {
                lookup.insert(slot, sources.size());
                sources.append(QVariantMap{{"slot", slot}, {"name", binding["sourceName"].toString()},
                                           {"targets", QStringList{}}});
            }
            auto source = sources[lookup[slot]].toMap();
            auto targets = source["targets"].toStringList();
            QStringList reference{widget["title"].toString(widget["kind"].toString()), QString::fromLatin1(role)};
            for (const auto *field : {"entityId", "service"}) {
                const auto id = binding.value(field).toString();
                if (!id.isEmpty()) reference.append(id);
            }
            targets.append(reference.join(" · "));
            source["targets"] = targets;
            sources[lookup[slot]] = source;
        }
    }
    return sources;
}

QJsonObject DesktopArchive::remapImportedProfile(QJsonObject profile, const QVariantMap &destinations,
                                                 const QVariantList &installations, QString &error) {
    QHash<QString, QString> names;
    for (const auto &item : installations) {
        const auto house = item.toMap();
        names.insert(house.value("id").toString(), house.value("name").toString());
    }
    auto widgets = profile["widgets"].toArray();
    for (qsizetype i = 0; i < widgets.size(); ++i) {
        auto widget = widgets[i].toObject();
        auto settings = widget["settings"].toObject();
        for (const auto *role : {"display", "action", "templateHome"}) {
            if (!settings.value(role).isObject()) continue;
            auto binding = settings.value(role).toObject();
            const auto slot = binding.value("sourceSlot").toString();
            const auto id = slot.isEmpty() ? QString{} : destinations.value(slot).toString();
            if (!id.isEmpty()) {
                if (!names.contains(id)) {
                    error = "A selected Home Assistant installation no longer exists. Choose another installation.";
                    return {};
                }
                binding["installationId"] = id;
                binding["installationName"] = names.value(id);
                binding.remove("sourceSlot");
                binding.remove("sourceName");
            }
            settings[role] = binding;
        }
        if (widget.contains("settings")) widget["settings"] = settings;
        widgets[i] = widget;
    }
    profile["widgets"] = widgets;
    return profile;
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
    // Match local profile creation. The configuration byte budget bounds the
    // collection, and each layout must still fit the individual YAML reader.
    if (QJsonDocument(bundle).toJson(QJsonDocument::Compact).size() > ConfigurationFile::maximumBytes) return false;
    QSet<QString> names;
    for (const auto &value : profiles) {
        const auto p = value.toObject();
        const auto name = p["profile"].toObject()["name"].toString().toLower();
        if (!validProfile(p) || names.contains(name) ||
            DesktopLayoutYaml::encode(DesktopLayoutYaml::profileDocument(p)).size() > maximumBytes) return false;
        names.insert(name);
    }
    return names.contains(bundle["current"].toString().toLower()) && names.contains(bundle["default"].toString().toLower());
}
QJsonObject DesktopArchive::withoutDocumentLinks(QJsonObject bundle) {
    auto profiles = bundle.value("profiles").toArray();
    for (qsizetype i = 0; i < profiles.size(); ++i)
        profiles[i] = unlinkDocuments(profiles.at(i).toObject());
    bundle["profiles"] = profiles;
    return bundle;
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
    qint64 remaining = ConfigurationFile::maximumBytes;
    for (const auto &name : profiles.entryList({"*.yaml"}, QDir::Files, QDir::Name)) {
        const auto profile = unlinkDocuments(loadLayout(profiles, QFileInfo(name).completeBaseName(), state, error));
        if (!error.isEmpty()) return {};
        // Stop retaining profiles as soon as the configuration cannot fit.
        // ConfigurationFile checks the complete encoded file, including other settings.
        remaining -= QJsonDocument(profile).toJson(QJsonDocument::Compact).size();
        if (remaining < 0) {
            error = "The combined Desktop profiles exceed the 32 MiB configuration limit. Export profiles separately or reduce their size.";
            return {};
        }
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
    for (const auto &value : bundle["profiles"].toArray()) {
        const auto p = unlinkDocuments(value.toObject());
        const auto name = p["profile"].toObject()["name"].toString();
        const auto error = DesktopLayoutYaml::write(QDir(directory).filePath("profiles/" + name + ".yaml"), DesktopLayoutYaml::profileDocument(p));
        if (!error.isEmpty()) return error;
    }
    return writeObject(QDir(directory).filePath("global.yaml"), {{"settings", QJsonObject{
        {"profile.current", bundle["current"]}, {"profile.default", bundle["default"]}}}});
}
QJsonObject DesktopArchive::readProfile(const QString &path, QString &error) {
    const auto wrapper = DesktopLayoutYaml::read(path, error);
    const auto p = DesktopLayoutYaml::decodeProfile(wrapper["profile"].toObject(), error);
    if (error.isEmpty() && (wrapper["format"] != "WHAT Desktop profile" ||
        (wrapper["version"] != QJsonValue(1) && wrapper["version"] != QJsonValue(2)) || !validProfile(p)))
        error = "This is not a supported WHAT Desktop profile.";
    return error.isEmpty() ? portableBindings(p) : QJsonObject{};
}
QString DesktopArchive::writeProfile(const QString &path, const QJsonObject &p) {
    if (!validProfile(p)) return "Invalid Desktop profile.";
    return DesktopLayoutYaml::write(path, {{"format", "WHAT Desktop profile"}, {"version", 2},
        {"profile", DesktopLayoutYaml::profileDocument(portableBindings(p))}});
}

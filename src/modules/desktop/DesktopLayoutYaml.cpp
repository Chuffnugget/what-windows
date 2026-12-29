#include "DesktopLayoutYaml.h"
#include "DesktopArchive.h"
#include "DesktopLovelace.h"
#include "app/ConfigurationFile.h"
#include "app/SettingsStore.h"
#include <QCryptographicHash>
#include "comms/NetworkServiceCamera.h"
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <limits>

namespace {
QString widgetType(const QString &kind) {
    if (kind.startsWith("Ha")) return "home_assistant";
    if (kind == "HomeMarker" || kind == "JumpLink") return "navigation";
    return "desktop";
}

void emitValue(YAML::Emitter &out, const QJsonValue &value) {
    if (value.isObject()) {
        const auto object = value.toObject();
        out << YAML::BeginMap;
        QStringList keys = object.keys();
        if (object.contains("subtype") && object.contains("location")) {
            const QStringList header{"id", "name", "type", "subtype", "location", "size", "state", "settings"};
            QStringList ordered;
            for (const auto &key : header)
                if (keys.removeOne(key)) ordered.append(key);
            keys = ordered + keys;
        }
        for (const auto &key : keys) {
            out << YAML::Key << key.toStdString() << YAML::Value;
            emitValue(out, object[key]);
        }
        out << YAML::EndMap;
    } else if (value.isArray()) {
        out << YAML::BeginSeq;
        for (const auto &entry : value.toArray()) emitValue(out, entry);
        out << YAML::EndSeq;
    } else if (value.isString()) {
        out << YAML::DoubleQuoted << value.toString().toStdString();
    } else if (value.isDouble()) {
        const auto number = value.toVariant();
        if (number.typeId() == QMetaType::LongLong) out << number.toLongLong();
        else out << value.toDouble();
    } else if (value.isBool()) {
        out << value.toBool();
    } else {
        out << YAML::Null;
    }
}

constexpr double maximumCoordinate = 10000000;

bool validDimension(const QJsonValue &value, bool positive) {
    return value.isDouble() && std::isfinite(value.toDouble()) &&
        std::abs(value.toDouble()) <= maximumCoordinate && (!positive || value.toDouble() > 0);
}

// Null binding fields are placeholders for a choice the user hasn't made yet.
// The runtime receives the original sparse binding, including any export/review metadata.
QJsonObject bindingFields(std::initializer_list<const char *> keys) {
    QJsonObject fields;
    for (const auto *key : keys) fields[key] = QJsonValue::Null;
    return fields;
}

QJsonObject settingDefaults(const QString &kind) {
    static const auto byKind = [] {
        QHash<QString, QJsonObject> result;
        for (const auto &item : DesktopArchive::widgetCatalogue()) {
            const auto entry = item.toMap();
            if (entry.contains("page")) continue;
            const auto kind = entry.value("kind").toString();
            QJsonObject options{{"icon", ""}, {"iconColor", ""}, {"visible", true},
                {"templateHome", bindingFields({"installationId", "installationName"})}};
            if (!entry.value("navigation").toBool()) options["caption"] = "";
            if (QStringList{"HaGauge","HaValue","HaEntity","HaSlider","HaNumber","HaGraph"}.contains(kind))
                options["decimals"] = QJsonValue::Null;
            if (kind == "HaGraph")
                options["graph"] = QJsonObject{{"hours_to_show", 1}, {"points_per_hour", 120},
                    {"graph", "line"}, {"smoothing", false}, {"line_width", 2},
                    {"primary", QJsonObject{}}, {"entities", QJsonArray{}}};
            if (kind == "HaEntity" || kind == "HaCamera") options["cameraFps"] = 24;
            if (entry.value("navigation").toBool()) {
                options["iconOnly"] = false;
                options["panAnimated"] = true;
                options["panDurationMs"] = 550;
                if (kind == "JumpLink") options["targetIdKey"] = "";
                else options["label"] = QJsonValue::Null; // Localized Home label.
            }
            if (kind == "Performance") options["measuring"] = true;
            if (kind == "Monitor") options["monitorId"] = "";
            if (kind == "HaGauge") {
                options["gaugeMin"] = QJsonValue::Null;
                options["gaugeMax"] = QJsonValue::Null;
                options["warningThreshold"] = QJsonValue::Null;
            }
            if (entry.contains("filter")) {
                options["followEntityName"] = QJsonValue::Null;
                auto display = bindingFields({"installationId", "installationName", "entityId", "entityName", "registryId"});
                if (kind == "HaEntity") display["icon"] = QJsonValue::Null;
                if (kind != "HaEntity" && kind != "HaLight" && kind != "HaGraph" && kind != "HaCamera"
                        && kind != "HaCalendar" && kind != "HaWeather") display["attribute"] = QJsonValue::Null;
                options["display"] = display;
                if (entry.value("control").toBool() && kind != "HaEntity" && kind != "HaLight")
                    options["action"] = bindingFields({"installationId", "installationName", "entityId", "entityName",
                                                       "registryId", "service", "variant", "field", "data"});
            } else if (kind == "HaPage") {
                options["action"] = bindingFields({"installationId", "installationName", "service"});
            } else if (kind == "HaLovelace") {
                options["display"] = bindingFields({"installationId", "installationName"});
                options["lovelaceYaml"] = "";
            }
            result.insert(kind, options);
        }
        return result;
    }();
    return byKind.value(kind);
}

QJsonObject projectSettings(QJsonObject values, const QJsonObject &defaults, bool expand) {
    for (auto it = defaults.begin(); it != defaults.end(); ++it) {
        const auto value = values.value(it.key());
        if (expand && value.isUndefined()) values[it.key()] = it.value();
        else if (it.value().isObject() && value.isObject()) {
            const auto binding = projectSettings(value.toObject(), it.value().toObject(), expand);
            if (!expand && binding.isEmpty()) values.remove(it.key());
            else values[it.key()] = binding;
        } else if (!expand && value == it.value()) values.remove(it.key());
    }
    return values;
}
}

QJsonObject DesktopLayoutYaml::widgetDocument(const QJsonObject &widget) {
    const auto kind = widget["kind"].toString("Performance");
    QJsonObject doc{{"id", widget["idKey"].toVariant().toString()}, {"name", widget["title"]},
            {"type", widgetType(kind)}, {"subtype", kind},
            {"location", QJsonObject{{"x", widget["posX"]}, {"y", widget["posY"]}}},
            {"size", QJsonObject{{"width", widget["w"]}, {"height", widget["h"]}}},
            {"settings", projectSettings(widget["settings"].toObject(), settingDefaults(kind), true)}};
    const auto state = widget["state"].toObject();
    const auto defaultHeight = widgetType(kind) == "navigation" ? 44.0 : widget["h"].toDouble(260);
    doc["state"] = QJsonObject{{"collapsed", state["collapsed"].toBool()},
                               {"expanded_height", state["expandedHeight"].toDouble(qBound(0.0, defaultHeight, 1600.0))}};
    return doc;
}

QJsonObject DesktopLayoutYaml::decodeWidget(const QJsonObject &doc, QString &error, bool allowOmittedGeometry) {
    const auto fail = [&](const QString &message) { error = message; return QJsonObject{}; };
    const QStringList fields{"id", "name", "type", "subtype", "location", "size", "settings"};
    for (const auto &key : doc.keys())
        if (key != "state" && !fields.contains(key)) return fail(QString("Unknown widget field '%1'.").arg(key));
    for (const auto &key : fields)
        if (!doc.contains(key) && !(allowOmittedGeometry && key == "name"))
            return fail(QString("Missing widget field '%1'.").arg(key));
    static const QRegularExpression kindPattern(QStringLiteral("\\A[A-Za-z][A-Za-z0-9_.-]{0,79}\\z"));
    const auto kind = doc["subtype"].toString();
    if (!kindPattern.match(kind).hasMatch()) return fail("Enter a valid widget subtype.");
    if (doc["type"] != widgetType(kind))
        return fail(QString("The type for %1 is %2.").arg(kind, widgetType(kind)));
    if (!DesktopArchive::validWidgetId(doc["id"].toString()))
        return fail("The widget needs a valid id.");
    if (doc.contains("name") && !doc["name"].isString()) return fail("The widget name must be text.");
    const auto location = doc["location"].toObject(), size = doc["size"].toObject();
    const auto validPair = [&](const QString &key, const QString &first, const QString &second, bool positive) {
        if (!doc[key].isObject()) return false;
        const auto pair = doc[key].toObject();
        for (auto it = pair.begin(); it != pair.end(); ++it) {
            if ((it.key() != first && it.key() != second) || !validDimension(it.value(), positive)) return false;
        }
        return allowOmittedGeometry || pair.size() == 2;
    };
    if (!validPair("location", "x", "y", false))
        return fail("Location needs numeric x and y coordinates between -10000000 and 10000000.");
    if (!validPair("size", "width", "height", true))
        return fail("Size needs positive numeric width and height.");
    if (!doc["settings"].isObject()) return fail("Widget settings must be a mapping.");
    const auto defaults = settingDefaults(kind);
    const auto settings = projectSettings(doc["settings"].toObject(), defaults, false);
    if (kind == "HaGraph" && settings.contains("graph")) {
        if (!settings["graph"].isObject()) return fail("Use a mapping for settings.graph.");
        const auto graph = settings["graph"].toObject();
        if (graph.contains("primary") && !graph["primary"].isObject())
            return fail("Use a mapping for settings.graph.primary.");
        if (graph.contains("entity") || graph.contains("series") || graph.contains("slots"))
            return fail("Use display for the main reading and settings.graph.entities for other series.");
        for (const auto &key : {"hours_to_show", "points_per_hour", "line_width", "history_interval", "update_interval"}) {
            if (graph.contains(key) && (!graph[key].isDouble() || graph[key].toDouble() <= 0))
                return fail(QString("Enter a positive number for settings.graph.%1.").arg(key));
        }
        if (graph.contains("entities") && !graph["entities"].isArray())
            return fail("Use a list of additional entities for settings.graph.entities.");
        const double hours = graph["hours_to_show"].toDouble(1.);
        if (hours < 0.05 || hours > 8784 || graph["points_per_hour"].toDouble(120.) > 720)
            return fail("Choose between 3 minutes and 366 days and up to 720 points per hour.");
        if (graph["period"] == "5minute" && hours > 24 * 31)
            return fail("Choose hourly or coarser statistics for more than 31 days.");
        if (graph.contains("period") && !QStringList{"auto", "5minute", "hour", "day", "week", "month", "year"}.contains(graph["period"].toString()))
            return fail("Choose a statistics period such as hour or day.");
        for (const auto &suffix : {QString(), QStringLiteral("_secondary")}) {
            const auto side = graph["y_axis"].toObject().value(suffix.isEmpty() ? "primary" : "secondary").toObject();
            const auto bound = [&](const QString &name, double &value) {
                const auto limit = side.contains(name) ? side.value(name) : graph[name + suffix];
                if (limit.isUndefined() || limit.isNull()) return true;
                const auto token = limit.toString().trimmed();
                const bool soft = token.startsWith('~');
                bool parsed = false;
                const double number = limit.isDouble() ? limit.toDouble() : token.mid(soft ? 1 : 0).toDouble(&parsed);
                if ((!limit.isDouble() && !parsed) || !std::isfinite(number)) return false;
                if (!soft) value = number;
                return true;
            };
            double lower = -std::numeric_limits<double>::infinity(), upper = -lower;
            if (!bound("lower_bound", lower) || !bound("upper_bound", upper))
                return fail("Use a number or a soft limit such as ~100 for each graph bound.");
            if (lower >= upper)
                return fail("Each lower graph bound must be below the corresponding upper bound.");
        }
        const auto rows = graph["entities"].toArray();
        if (rows.size() > 15) return fail("Choose up to 15 additional graph series.");
        static const QRegularExpression entity(QStringLiteral("\\A[a-z0-9_]+\\.[a-z0-9_]+\\z"));
        for (const auto &row : rows) {
            const auto id = row.isString() ? row.toString() : row.toObject()["entity"].toString();
            if ((id.size() > 255 || !entity.match(id).hasMatch()) && !row.toObject()["static_value"].isDouble())
                return fail("Each graph series needs an entity ID or a numeric static_value.");
        }
    }
    if (kind == "Monitor" && settings.contains("monitorId")) {
        static const QRegularExpression id(QStringLiteral("\\A[0-9a-f]{24}\\z"));
        const auto target = settings.value("monitorId");
        if (!target.isString() || (!target.toString().isEmpty() && !id.match(target.toString()).hasMatch()))
            return fail("Use a monitor ID from this PC or leave monitorId empty.");
    }
    if (defaults.contains("cameraFps") && settings.contains("cameraFps")) {
        const int fps = settings.value("cameraFps").toInt();
        if (fps != 1 && !DesktopCameraFlow::validRate(fps))
            return fail("Use 1, 5, 10, 15, 24 or 30 for settings.cameraFps.");
    }
    if (kind == "HaLovelace") {
        if (settings.contains("lovelaceYaml") && !settings["lovelaceYaml"].isString())
            return fail("Lovelace YAML must be text.");
        if (!allowOmittedGeometry) {
            if (settings.contains("dashboard"))
                return fail("Use Import Lovelace YAML to create a dashboard profile.");
            const auto yaml = settings["lovelaceYaml"].toString();
            if (!yaml.isEmpty()) {
                const auto config = DesktopLovelace::parse(yaml.toUtf8(), error);
                if (!error.isEmpty()) return {};
                if (config.contains("views")) return fail("A freeform widget takes one Lovelace card.");
            }
        }
    }
    if (!allowOmittedGeometry) {
        static const QRegularExpression expression(QStringLiteral("\\{[\\{%#]"));
        const auto data = settings["action"].toObject()["data"].toObject();
        int count = 0;
        for (const auto &value : data)
            if (value.isString() && expression.match(value.toString()).hasMatch() && ++count > maximumActionTemplates)
                return fail(QString("Use at most %1 action templates. Other fields can use literal values.").arg(maximumActionTemplates));
        for (auto it = defaults.begin(); it != defaults.end(); ++it) {
            const auto value = settings.value(it.key());
            if (value.isUndefined()) continue;
            // Lovelace source is opaque here, even if a Markdown card contains Jinja.
            if (kind == "HaLovelace" && it.key() == "lovelaceYaml") continue;
            const QStringList templateFields{"visible", "caption", "icon", "iconColor", "label", "decimals",
                                              "gaugeMin", "gaugeMax", "warningThreshold"};
            if (value.isString() && expression.match(value.toString()).hasMatch()) {
                if (!templateFields.contains(it.key()) || value.toString().size() > 1024)
                    return fail(QString("Invalid template for settings.%1.").arg(it.key()));
                continue;
            }
            if (it.key() == "followEntityName" && !value.isBool())
                return fail("Use true, false or null for settings.followEntityName.");
            if ((it.value().isBool() && !value.isBool()) || (it.value().isString() && !value.isString()))
                return fail(QString("Enter %1 for settings.%2.").arg(it.value().isBool() ? "true or false" : "text", it.key()));
            if (it.key() == "decimals" && (!value.isDouble() || value != QJsonValue(value.toInt())
                    || value.toInt() < 0 || value.toInt() > 6))
                return fail("Use 0 through 6 decimal places.");
            if ((it.key() == "gaugeMin" || it.key() == "gaugeMax" || it.key() == "warningThreshold") && !value.isDouble())
                return fail(QString("Enter a number or null for settings.%1.").arg(it.key()));
            if (it.key() == "panDurationMs" && (!value.isDouble() || value != QJsonValue(value.toInt())
                    || value.toInt() < 100 || value.toInt() > 3000))
                return fail("Enter a panDurationMs between 100 and 3000 milliseconds.");
        }
    }
    if (!DesktopArchive::validWidgetBindings(kind, settings))
        return fail("Check the Home Assistant display and action bindings in settings.");
    QJsonObject widget{{"kind", kind}, {"title", doc["name"]}, {"idKey", doc["id"]},
            {"posX", location["x"]}, {"posY", location["y"]}, {"w", size["width"]},
            {"h", size["height"]}, {"settings", settings}};
    if (doc.contains("state")) {
        const auto state = doc["state"].toObject();
        const auto height = state["expanded_height"];
        if (state.size() != 2 || !state["collapsed"].isBool() || !height.isDouble()
                || height.toDouble() < 0 || height.toDouble() > 1600)
            return fail("State needs a boolean collapsed and an expanded_height between 0 and 1600.");
        widget["state"] = QJsonObject{{"collapsed", state["collapsed"]}, {"expandedHeight", height}};
    }
    return widget;
}

QJsonObject DesktopLayoutYaml::profileDocument(QJsonObject profile) {
    QJsonArray widgets;
    const auto states = profile.take("widgetState").toObject();
    for (const auto &entry : profile["widgets"].toArray()) {
        auto widget = entry.toObject();
        // Older grids could omit the ID and let the board assign one on load.
        if (widget["idKey"].toVariant().toString().isEmpty())
            widget["idKey"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto id = widget["idKey"].toVariant().toString();
        if (!widget.contains("state") && states.contains(id)) widget["state"] = states[id];
        widgets.append(widgetDocument(widget));
    }
    profile["layout_version"] = 1;
    profile["widgets"] = widgets;
    return profile;
}

QJsonObject DesktopLayoutYaml::decodeProfile(QJsonObject document, QString &error) {
    if (!document.contains("layout_version")) {
        // Legacy profile files and version-one backups used the board's model roles.
        for (const auto &entry : document["widgets"].toArray()) {
            if (entry.toObject().contains("subtype") || entry.toObject().contains("location")) {
                error = "Missing layout_version for this widget layout.";
                return {};
            }
        }
        return document;
    }
    if (document.take("layout_version") != QJsonValue(1) || !document["widgets"].isArray()) {
        error = "Unsupported Desktop layout version or invalid widgets list.";
        return {};
    }
    QJsonArray widgets;
    QSet<QString> ids;
    auto states = document.value("widgetState").toObject();
    for (const auto &entry : document["widgets"].toArray()) {
        auto widget = decodeWidget(entry.toObject(), error, true);
        const auto id = widget["idKey"].toString();
        if (error.isEmpty() && ids.contains(id)) error = "Duplicate widget id.";
        if (!error.isEmpty()) {
            error = QString("Widget %1: %2").arg(widgets.size() + 1).arg(error);
            return {};
        }
        ids.insert(id);
        if (widget.contains("state")) states[id] = widget.take("state");
        widgets.append(widget);
    }
    document["widgets"] = widgets;
    if (!states.isEmpty()) document["widgetState"] = states;
    return document;
}

QByteArray DesktopLayoutYaml::encode(const QJsonObject &doc) {
    YAML::Emitter out;
    emitValue(out, doc);
    // The portable wrapper and saved card state can push an otherwise valid
    // layout over the reader's limit. Try compact YAML flow syntax first.
    if (qint64(out.size()) + 1 > DesktopArchive::maximumBytes)
        return QJsonDocument(doc).toJson(QJsonDocument::Compact);
    return QByteArray(out.c_str(), out.size()) + '\n';
}

QJsonObject DesktopLayoutYaml::parse(const QByteArray &bytes, QString &error) {
    if (bytes.size() > DesktopArchive::maximumBytes) {
        error = "Desktop YAML exceeds the 16 MiB limit.";
        return {};
    }
    return QJsonObject::fromVariantMap(SettingsStore::parseYamlMapping(bytes, error));
}

QJsonObject DesktopLayoutYaml::read(const QString &path, QString &error) {
    QFile file(path);
    return read(file, error);
}

QJsonObject DesktopLayoutYaml::read(QFile &file, QString &error, QByteArray *digest) {
    QByteArray bytes;
    error = ConfigurationFile::readComplete(file, bytes, DesktopArchive::maximumBytes);
    if (!error.isEmpty()) return {};
    if (digest) *digest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    // Existing files were written by Qt's JSON encoder. Keep its exact string
    // and number handling for legacy documents, including escaped Unicode.
    if (bytes.trimmed().startsWith('{')) {
        const auto json = QJsonDocument::fromJson(bytes);
        if (json.isObject() && !json.object().contains("layout_version")
            && (json.object().contains("widgets") || json.object()["version"] == QJsonValue(1)))
            return json.object();
    }
    return parse(bytes, error);
}

QJsonObject DesktopLayoutYaml::readLocalProfile(const QString &path, QString &error, QByteArray *digest) {
    QFile file(path);
    auto document = read(file, error, digest);
    if (!error.isEmpty()) return {};
    if (document.value("layout_version") == QJsonValue(1)) {
        // Earlier boards snapped an accepted position after clamping it. The largest
        // selectable grid step is 2000, so the rounded integer can overshoot by at most 1000.
        auto widgets = document["widgets"].toArray();
        for (qsizetype i = 0; i < widgets.size(); ++i) {
            auto widget = widgets[i].toObject();
            auto location = widget["location"].toObject();
            bool repaired = false;
            for (const auto *axis : {"x", "y"}) {
                const auto value = location.value(axis);
                const auto number = value.toDouble();
                if (value.isDouble() && number == std::trunc(number) && std::abs(number) > maximumCoordinate
                        && std::abs(number) <= maximumCoordinate + 1000) {
                    location[axis] = std::copysign(maximumCoordinate, number);
                    repaired = true;
                }
            }
            if (repaired) {
                widget["location"] = location;
                widgets[i] = widget;
            }
        }
        if (document["widgets"].isArray()) document["widgets"] = widgets;
    }
    return decodeProfile(document, error);
}

QString DesktopLayoutYaml::write(const QString &path, const QJsonObject &document, QByteArray *digest) {
    const auto bytes = encode(document);
    // The profile and archive wrappers also consume the reader's depth and value budgets.
    // Check the actual bytes before replacing a working file.
    QString error;
    parse(bytes, error);
    if (!error.isEmpty()) return error;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return file.errorString();
    if (digest && QFile::exists(path)) {
        // Check after serialization, immediately before commit. An empty
        // placeholder can still be recovered by an outstanding local save.
        QFile current(path);
        QByteArray previous;
        const auto failure = ConfigurationFile::readComplete(current, previous, DesktopArchive::maximumBytes);
        if (!failure.isEmpty()) return QStringLiteral("Cannot verify %1 before saving: %2").arg(path, failure);
        if (!previous.isEmpty() && QCryptographicHash::hash(previous, QCryptographicHash::Sha256) != *digest)
            return QStringLiteral("%1 changed outside WHAT. The file was preserved. Move it aside to save your local edits, or switch away and back to reload it if you have no pending edits.").arg(path);
    }
    if (!file.commit()) return file.errorString();
    if (digest) *digest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    return {};
}

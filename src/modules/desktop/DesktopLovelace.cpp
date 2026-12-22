#include "DesktopLovelace.h"
#include "DesktopArchive.h"
#include "DesktopLayoutYaml.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <yaml-cpp/eventhandler.h>
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace {
// The original dashboard and individual cards share the profile's 16 MiB budget.
constexpr qsizetype maximumBytes = 2 * 1024 * 1024;
constexpr int maximumDepth = 32;
constexpr int maximumNodes = 50000;

[[noreturn]] void fail(const QString &message) {
    throw std::runtime_error(message.toStdString());
}

void checkKey(const QString &key) {
    if (key.isEmpty() || key.size() > 1024 || key.contains(QChar::Null) || !key.isValidUtf16())
        fail("Use nonempty text keys of at most 1024 characters.");
    if (key == "<<" || key == "__proto__" || key == "constructor" || key == "prototype")
        fail("Unsupported Lovelace mapping key: " + key);
}

QJsonValue scalar(const QString &text) {
    // Only plain scalars are resolved. In particular, on/off are HA states,
    // and times, leading zeroes and quoted numbers must remain text.
    if (text == "true" || text == "True" || text == "TRUE") return true;
    if (text == "false" || text == "False" || text == "FALSE") return false;
    static const QRegularExpression number(QStringLiteral(
        R"(\A[+-]?(?:(?:0|[1-9][0-9]*)(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?\z)"));
    if (!number.match(text).hasMatch()) return text;
    bool ok = false;
    const auto value = text.toDouble(&ok);
    if (!ok || !std::isfinite(value) || std::abs(value) > 9007199254740991.0)
        fail("Number outside the supported range. Quote long IDs to keep them as text.");
    return value;
}

// Enforce limits as events arrive, before yaml-cpp can construct an alias
// graph or a deeply nested document. Also catch duplicates before JSON conversion.
class Reader final : public YAML::EventHandler {
    struct Frame {
        bool sequence = false;
        QJsonArray array;
        QJsonObject object;
        QString key;
    };
    QList<Frame> stack;
    int remaining = maximumNodes;
    bool started = false;

    bool atKey() const {
        return !stack.isEmpty() && !stack.last().sequence && stack.last().key.isEmpty();
    }
    void check(const std::string &tag) {
        if (--remaining < 0) fail("Too many Lovelace values.");
        if (tag != "?" && tag != "!" && tag != "tag:yaml.org,2002:str")
            fail("YAML tags such as !include and !secret are not supported. Paste expanded dashboard YAML.");
    }
    void append(const QJsonValue &value) {
        if (stack.isEmpty()) {
            if (!value.isObject()) fail("Paste one dashboard or card mapping.");
            document = value.toObject();
        } else if (atKey()) {
            fail("Lovelace mapping keys must be text.");
        } else {
            auto &parent = stack.last();
            if (parent.sequence) parent.array.append(value);
            else {
                parent.object.insert(parent.key, value);
                parent.key.clear();
            }
        }
    }
    void start(const std::string &tag, bool sequence) {
        check(tag);
        if (stack.size() >= maximumDepth) fail("Lovelace YAML is nested too deeply.");
        if (atKey()) fail("Lovelace mapping keys must be text.");
        stack.emplaceBack().sequence = sequence;
    }
public:
    QJsonObject document;

    void OnDocumentStart(const YAML::Mark &) override {
        if (started) fail("Paste just one YAML document.");
        started = true;
    }
    void OnDocumentEnd() override {}
    void OnAnchor(const YAML::Mark &, const std::string &) override {
        fail("YAML anchors are not supported. Paste expanded dashboard YAML.");
    }
    void OnAlias(const YAML::Mark &, YAML::anchor_t) override {
        fail("YAML aliases are not supported. Paste expanded dashboard YAML.");
    }
    void OnNull(const YAML::Mark &, YAML::anchor_t) override {
        check("?");
        append(QJsonValue::Null);
    }
    void OnScalar(const YAML::Mark &mark, const std::string &tag, YAML::anchor_t,
                  const std::string &value) override {
        check(tag);
        if (!QByteArrayView(value.data(), qsizetype(value.size())).isValidUtf8())
            fail("Invalid Unicode in Lovelace YAML.");
        const auto text = QString::fromStdString(value);
        if (atKey()) {
            checkKey(text);
            auto &frame = stack.last();
            if (frame.object.size() >= 4096) fail("Too many keys in one Lovelace mapping.");
            if (frame.object.contains(text))
                fail(QString("Duplicate YAML key '%1' on line %2.").arg(text).arg(mark.line + 1));
            frame.key = text;
        } else {
            append(tag == "?" ? scalar(text) : QJsonValue(text));
        }
    }
    void OnMapStart(const YAML::Mark &, const std::string &tag, YAML::anchor_t, YAML::EmitterStyle::value) override {
        start(tag, false);
    }
    void OnMapEnd() override { append(stack.takeLast().object); }
    void OnSequenceStart(const YAML::Mark &, const std::string &tag, YAML::anchor_t, YAML::EmitterStyle::value) override {
        start(tag, true);
    }
    void OnSequenceEnd() override { append(stack.takeLast().array); }
};

// The editor also submits JSON directly. Keep both entry points subject to
// the same limits, including unknown fields on cards WHAT cannot render.
struct Budget {
    int remaining = maximumNodes;
    qsizetype characters = maximumBytes;
    qsizetype conditions = 0;

    void visit(const QJsonValue &value, int depth) {
        if (--remaining < 0) fail("Too many Lovelace values.");
        if ((value.isArray() || value.isObject()) && depth >= maximumDepth)
            fail("Lovelace YAML is nested too deeply.");
        if (value.isObject()) {
            const auto object = value.toObject();
            if (object.size() > 4096) fail("Too many keys in one Lovelace mapping.");
            remaining -= int(object.size());
            for (auto it = object.begin(); it != object.end(); ++it) {
                checkKey(it.key());
                characters -= it.key().size();
                // Each predicate can create a state subscription, even on hidden cards.
                if (it.key() == "conditions" || it.key() == "visibility" || it.key() == "state_filter") {
                    conditions += it.value().toArray().size();
                    if (conditions > DesktopArchive::maximumWidgets) fail("Too many Lovelace visibility conditions.");
                }
                visit(it.value(), depth + 1);
            }
        } else if (value.isArray()) {
            for (const auto &item : value.toArray()) visit(item, depth + 1);
        } else if (value.isString()) {
            const auto text = value.toString();
            characters -= text.size();
            if (text.contains(QChar::Null) || !text.isValidUtf16()) fail("Invalid text in Lovelace YAML.");
        } else if (value.isDouble() && (!std::isfinite(value.toDouble()) || std::abs(value.toDouble()) > 9007199254740991.0)) {
            fail("Number outside the supported range. Quote long IDs to keep them as text.");
        }
        if (characters < 0) fail("Lovelace data exceeds 2 MiB.");
    }
};

struct Dashboard {
    qsizetype items = 0;
    qsizetype sections = 0;

    void count(qsizetype amount) {
        items += amount;
        if (items > DesktopArchive::maximumWidgets)
            fail(QString("Use at most %1 Lovelace cards, badges and entity rows in total.")
                 .arg(DesktopArchive::maximumWidgets));
    }

    // Community cards preserve their own schema. Charge their nested content
    // against the same budget as native layout children before QML adapts it.
    void communityChildren(const QJsonObject &parent) {
        for (const auto *key : {"cards","buttons","chips","entities","series","cameras","slots",
                                "badges","stop_all_entities","include"}) {
            const auto entries = parent[key].toArray();
            count(entries.size());
            for (const auto &child : entries)
                if (child.isObject()) communityChildren(child.toObject());
        }
        for (const auto *key : {"card","chip","row","head"}) {
            if (!parent[key].isObject()) continue;
            count(1);
            communityChildren(parent[key].toObject());
        }
        if (parent["type"] == "custom:state-switch") {
            const auto states = parent["states"].toObject();
            count(states.size());
            for (auto it = states.constBegin(); it != states.constEnd(); ++it)
                if (it.value().isObject()) communityChildren(it.value().toObject());
        }
        const auto tabs = parent["tabs"].toArray();
        for (const auto &tab : tabs) {
            if (tab.toObject()["card"].isObject()) communityChildren(tab.toObject());
            else count(1);
        }
        const auto fields = parent["custom_fields"].toObject();
        if (parent["type"] == "custom:button-card" || parent["type"] == "custom:button-text-card")
            count(DesktopLovelace::buttonReadings(fields).size());
        for (auto it = fields.constBegin(); it != fields.constEnd(); ++it)
            if (it.value().isObject()) communityChildren(it.value().toObject());
        if (parent["filter"].isObject()) communityChildren(parent["filter"].toObject());
    }
    void row(const QJsonValue &entry, const QString &path) {
        if (!entry.isObject() && entry.toString().trimmed().isEmpty())
            fail(path + " needs entity IDs or mappings.");
        const auto object = entry.toObject();
        const auto type = object["type"].toString();
        if (type.startsWith("custom:")) communityChildren(object);
        if (type == "conditional") {
            if (!object["conditions"].isArray()) fail(path + " needs a list of conditions.");
            count(1);
            row(object["row"], path + ".row");
        } else if (type == "grid" || type == "vertical-stack" || type == "horizontal-stack" ||
                   type == "entities" || type == "glance" || type == "history-graph" || type == "statistics-graph") {
            fail(path + " cannot contain a nested layout card.");
        }
    }
    void rows(const QJsonValue &list, const QString &path) {
        if (!list.isArray()) fail(path + " must be a list.");
        const auto entries = list.toArray();
        count(entries.size());
        for (const auto &entry : entries) row(entry, path);
    }

    void card(const QJsonObject &object, const QString &path) {
        count(1);
        const auto type = object["type"].toString().trimmed();
        if (type.isEmpty()) fail(path + " needs a card type.");
        if (type.startsWith("custom:") || type == "tabs" || type == "slides" || type == "expandable" ||
            type == "masonry" || type == "horizontal-layout" || type == "vertical-layout" || type == "grid-layout")
            communityChildren(object);
        if (type == "horizontal-stack" || type == "vertical-stack" || type == "grid")
            cardList(object["cards"], path + ".cards");
        if (type == "conditional") {
            if (!object["conditions"].isArray()) fail(path + ".conditions must be a list.");
            card(object["card"].toObject(), path + ".card");
        }
        if (type == "entity-filter" && object.contains("card")) {
            rows(object["entities"], path + ".entities");
            auto nested = object["card"].toObject();
            if (!object["card"].isObject()) fail(path + ".card must be a mapping.");
            if (!nested.contains("type")) nested["type"] = "entities";
            // The filter owns the rendered rows. Only count the child layout once.
            if (!nested.contains("entities")) nested["entities"] = QJsonArray{};
            card(nested, path + ".card");
        } else if (type == "entities" || type == "history-graph" || type == "entity-filter" ||
                   type == "glance" || type == "statistics-graph" ||
                   ((type == "calendar" || type == "picture-glance") && object.contains("entities"))) {
            rows(object["entities"], path + ".entities");
        }
        if (type == "heading" && object.contains("badges")) rows(object["badges"], path + ".badges");
        if ((type == "entity" || type == "tile" || type == "light" || type == "sensor" ||
             type == "thermostat" || type == "gauge" || type == "media-control") &&
            object["entity"].toString().trimmed().isEmpty())
            fail(path + ".entity needs an entity ID.");
    }
    void cardList(const QJsonValue &list, const QString &path) {
        if (!list.isArray()) fail(path + " must be a list of cards.");
        int i = 0;
        for (const auto &item : list.toArray())
            card(item.toObject(), path + QString("[%1]").arg(i++));
    }
    void check(const QJsonObject &doc) {
        if (!doc.contains("views")) {
            if (!doc.contains("type")) fail("Paste a dashboard with views or a card with a type.");
            card(doc, "Card");
            return;
        }
        if (!doc["views"].isArray()) fail("Dashboard views must be a list.");
        const auto views = doc["views"].toArray();
        if (views.size() > DesktopArchive::maximumWidgets) fail("Too many Lovelace views.");
        int i = 0;
        for (const auto &item : views) {
            const auto view = item.toObject();
            const auto path = QString("views[%1]").arg(i++);
            if (!item.isObject()) fail(path + " must be a view mapping.");
            if (view.contains("cards")) cardList(view["cards"], path + ".cards");
            if (view.contains("badges")) rows(view["badges"], path + ".badges");
            for (const auto *key : {"header", "footer"}) {
                const auto config = view[key].toObject();
                if (config.contains("card")) card(config["card"].toObject(), path + "." + key + ".card");
            }
            if (!view.contains("sections")) continue;
            if (!view["sections"].isArray()) fail(path + ".sections must be a list.");
            sections += view["sections"].toArray().size();
            if (sections > DesktopArchive::maximumWidgets) fail("Too many Lovelace sections.");
            int j = 0;
            for (const auto &entry : view["sections"].toArray()) {
                const auto section = entry.toObject();
                const auto where = path + QString(".sections[%1]").arg(j++);
                if (!entry.isObject()) fail(where + " must be a section mapping.");
                if (section.contains("cards")) cardList(section["cards"], where + ".cards");
            }
        }
    }
};

// Decluttering and Streamline keep their definitions outside the view tree.
// Expand literal scalar variables in a render-only copy. Nested template
// references, JS extensions, object injection and keys are never evaluated.
struct ViewTemplates {
    QJsonObject definitions;
    QJsonObject streamlined;
    Budget expansion;
    qsizetype replacementBytes = maximumBytes;

    static bool variables(const QJsonValue &data, QJsonObject &values) {
        if (data.isUndefined()) return true;
        const auto groups = data.isObject() ? QJsonArray{data} : data.toArray();
        if ((!data.isArray() && !data.isObject()) || groups.size() > 128) return false;
        for (const auto &group : groups) {
            if (!group.isObject()) return false;
            const auto object = group.toObject();
            for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
                if (it.value().isObject() || it.value().isArray() || it.value().isNull() ||
                    it.value().toString().size() > 4096 || it.key().size() > 128) return false;
                values.insert(it.key(), it.value());
                if (values.size() > 128) return false;
            }
        }
        return true;
    }

    QJsonValue expand(const QJsonValue &input, const QJsonObject *args = nullptr) {
        if (input.isArray()) {
            QJsonArray array;
            for (const auto &value : input.toArray()) array.append(expand(value, args));
            return array;
        }
        if (input.isObject()) {
            const auto object = input.toObject();
            const auto type = object.value("type").toString();
            if (!args && (type == "custom:decluttering-card" || type == "custom:streamline-card")) {
                const auto &library = type == "custom:decluttering-card" ? definitions : streamlined;
                const auto key = object["template"].toString();
                const auto definition = library.value(key).toObject();
                if (key.isEmpty() || !definition["card"].isObject()) return input;
                expansion.visit(definition, 0);
                QJsonObject values;
                if (!variables(definition["default"],values) || !variables(object["variables"],values)) return input;
                try {
                    const auto card = expand(definition["card"], &values);
                    if (!card.isObject() || !card.toObject()["type"].isString()) return input;
                    QJsonObject wrapper{{"type","vertical-stack"},{"_whatDerived",true},{"cards",QJsonArray{card}}};
                    if (object.contains("visibility")) wrapper.insert("visibility",object["visibility"]);
                    return wrapper;
                } catch (const std::invalid_argument &) {
                    return input; // Unresolved input. Preserve a placeholder, including on the action path.
                }
            }
            QJsonObject out;
            for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
                if (args && (it.key().endsWith("_javascript") || it.key().contains("[[")))
                    throw std::invalid_argument("Unsupported template key");
                out.insert(it.key(), expand(it.value(), args));
            }
            return out;
        }
        if (!args || !input.isString()) return input;
        const auto text = input.toString();
        if (!text.contains("[[")) return input;
        static const QRegularExpression token(QStringLiteral(R"re(\[\[\s*([A-Za-z0-9_.-]{1,128})\s*\]\])re"));
        auto matches = token.globalMatch(text);
        QString result;
        qsizetype previous = 0;
        while (matches.hasNext()) {
            const auto match = matches.next();
            const auto value = args->value(match.captured(1));
            if (value.isUndefined()) throw std::invalid_argument("Unresolved variable");
            const auto literal = value.toVariant().toString();
            replacementBytes -= literal.size();
            if (replacementBytes < 0) fail("Expanded Lovelace templates exceed the size limit.");
            if (match.capturedLength() == text.size()) return value;
            result += text.sliced(previous, match.capturedStart() - previous);
            result += literal;
            previous = match.capturedEnd();
        }
        result += text.sliced(previous);
        if (result.contains("[[")) throw std::invalid_argument("Unsupported expression");
        return result;
    }
};

bool protectedButton(const QJsonObject &card) {
    const auto guarded = [](const QJsonValue &v) {
        return !v.isUndefined() && !v.isNull() && v != false && v.toObject()["enabled"] != false;
    };
    if (card.contains("template") || guarded(card["lock"]) || guarded(card["protect"])) return true;
    for (const auto &key : {"press_action", "release_action", "icon_press_action", "icon_release_action"})
        if (card.contains(key)) return true;
    for (const auto &key : {"tap_action", "hold_action", "double_tap_action", "icon_tap_action",
                            "icon_hold_action", "icon_double_tap_action"})
        if (guarded(card[key].toObject()["protect"])) return true;
    return false;
}

void collectWarnings(const QJsonValue &value, QStringList &result) {
    if (value.isArray()) {
        for (const auto &item : value.toArray()) collectWarnings(item, result);
    } else if (value.isObject()) {
        const auto object = value.toObject();
        if ((object["type"] == "custom:button-card" || object["type"] == "custom:button-text-card")
                && protectedButton(object))
            result.prepend("Buttons with unresolved templates, protections or press/release actions are read-only. Use Home Assistant Web for these controls.");
        if (object["type"].toString().startsWith("custom:"))
            result.append("WHAT preserves the original community card YAML. Display templates use only readings shared with this PC after review. Third-party scripts and custom CSS stay inactive.");
        static const QStringList actions{"none", "toggle", "more-info", "navigate", "perform-action", "call-service"};
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (it.key().endsWith("_action") && it.value().isObject() &&
                !actions.contains(it.value().toObject()["action"].toString()))
                result.append("Some actions are unsupported and will remain inactive.");
            collectWarnings(it.value(), result);
        }
    }
}
}

bool DesktopLovelace::validate(const QJsonObject &doc, QString &error) {
    error.clear();
    try {
        Budget{}.visit(doc, 0);
        Dashboard{}.check(doc);
        if (QJsonDocument(doc).toJson(QJsonDocument::Compact).size() > maximumBytes)
            fail("Lovelace data exceeds 2 MiB.");
        return true;
    } catch (const std::exception &e) {
        error = QString::fromUtf8(e.what());
        return false;
    }
}

QJsonObject DesktopLovelace::parse(const QByteArray &bytes, QString &error, QStringList *warnings) {
    if (warnings) warnings->clear();
    try {
        if (bytes.size() > maximumBytes) fail("Lovelace YAML exceeds 2 MiB.");
        if (!bytes.isValidUtf8() || bytes.contains('\0')) fail("Use UTF-8 for Lovelace YAML.");
        std::istringstream input(bytes.toStdString());
        YAML::Parser parser(input);
        Reader reader;
        if (!parser.HandleNextDocument(reader)) fail("Paste a dashboard or a card.");
        parser.HandleNextDocument(reader); // Reader rejects a second document at its start.
        if (validate(reader.document, error)) {
            if (warnings) {
                collectWarnings(reader.document, *warnings);
                warnings->removeDuplicates();
            }
            return reader.document;
        }
    } catch (const std::exception &e) {
        error = QString::fromUtf8(e.what());
    }
    return {};
}

QByteArray DesktopLovelace::encode(const QJsonObject &doc) {
    QString error;
    if (!validate(doc, error)) return {};
    const auto bytes = DesktopLayoutYaml::encode(doc);
    if (bytes.size() <= maximumBytes) return bytes;
    return QJsonDocument(doc).toJson(QJsonDocument::Compact);
}

// Extract literal, display-only references from common button-card fields.
// No interpretation of expressions, action targets, URLs or HTML. The same
// list is used for sizing the import and for granting visible read watches.
QStringList DesktopLovelace::buttonReadings(const QJsonObject &fields) {
    static const QRegularExpression literal(QStringLiteral(
        R"re(\b(?:states\s*\[|get\s*\()\s*(['"])((?:sensor|binary_sensor|number|input_number)\.[a-z0-9_]{1,220})\1\s*[\])])re"));
    QStringList ids;
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        if (!it.value().isString()) continue;
        const auto value = it.value().toString().trimmed();
        if (value.size() > 65536 || !value.startsWith("[[[") || !value.endsWith("]]]")) continue;
        auto matches = literal.globalMatch(value);
        while (matches.hasNext()) {
            const auto id = matches.next().captured(2);
            if (!ids.contains(id)) ids.append(id);
            if (ids.size() == 16) return ids;
        }
    }
    return ids;
}

QJsonArray DesktopLovelace::renderedViews(const QJsonObject &document) {
    const auto views = document["views"].toArray();
    QString error;
    if (!validate(document, error)) return {};
    try {
        ViewTemplates resolver{document["decluttering_templates"].toObject(),
                               document["streamline_templates"].toObject()};
        const auto rendered = resolver.expand(views).toArray();
        if (validate({{"views", rendered}}, error)) return rendered;
    } catch (const std::exception &) {
        // The original, validated view can still render the other cards.
    }
    return views;
}

QStringList DesktopLovelace::warnings(const QJsonObject &doc) {
    QString error;
    if (!validate(doc, error)) return {error};
    QStringList result;
    collectWarnings(doc, result);
    result.removeDuplicates();
    return result;
}

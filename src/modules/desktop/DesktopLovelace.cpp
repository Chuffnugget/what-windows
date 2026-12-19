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

    void row(const QJsonValue &entry, const QString &path) {
        if (!entry.isObject() && entry.toString().trimmed().isEmpty())
            fail(path + " needs entity IDs or mappings.");
        const auto object = entry.toObject();
        const auto type = object["type"].toString();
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

void collectWarnings(const QJsonValue &value, QStringList &result) {
    if (value.isArray()) {
        for (const auto &item : value.toArray()) collectWarnings(item, result);
    } else if (value.isObject()) {
        const auto object = value.toObject();
        if (object["type"].toString().startsWith("custom:"))
            result.append("Custom cards are kept as YAML. WHAT cannot run third-party frontend code.");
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

QJsonObject DesktopLovelace::parse(const QByteArray &bytes, QString &error) {
    try {
        if (bytes.size() > maximumBytes) fail("Lovelace YAML exceeds 2 MiB.");
        if (!bytes.isValidUtf8() || bytes.contains('\0')) fail("Use UTF-8 for Lovelace YAML.");
        std::istringstream input(bytes.toStdString());
        YAML::Parser parser(input);
        Reader reader;
        if (!parser.HandleNextDocument(reader)) fail("Paste a dashboard or a card.");
        parser.HandleNextDocument(reader); // Reader rejects a second document at its start.
        if (validate(reader.document, error)) return reader.document;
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

QStringList DesktopLovelace::warnings(const QJsonObject &doc) {
    QString error;
    if (!validate(doc, error)) return {error};
    QStringList result;
    collectWarnings(doc, result);
    result.removeDuplicates();
    return result;
}

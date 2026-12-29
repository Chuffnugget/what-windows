#include "app/SettingsStore.h"
#include "DesktopIconOptions.h"
#include "SensorTrayManager.h"
#include "SensorPresentation.h"
#include "SensorSearch.h"
#include "TrayUi.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <QFontDialog>
#include <QFontMetricsF>
#include <QPainter>
#include <QBuffer>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QSet>
#include <QCursor>
#include <QTimer>
#include <cmath>
#include <QElapsedTimer>
#include <QApplication>
#include "modules/desktop/DesktopIconLibrary.h"

namespace {
bool usable(const QVariantMap &reading, double *numeric = nullptr) {
    if (!reading.value("available", false).toBool() || reading["value"].isNull())
        return false;
    if (reading["kind"] != "number")
        return true;
    bool ok = false;
    const double value = reading["value"].toDouble(&ok);
    if (!ok || !std::isfinite(value))
        return false;
    if (numeric)
        *numeric = value;
    return true;
}

QVariantMap defaults(QString id, QString name) {
    QFont font("Segoe UI", 11, QFont::DemiBold);
    return {{"id", id},
            {"name", name},
            {"foreground", "#ff66caff"},
            {"background", "#00000000"},
            {"font", font.toString()}};
}

QVariantMap mainDefaults() {
    auto row = defaults("main", "WHAT System Tray Icon");
    row["sensor"] = "";
    row["source"] = "";
    row["image"] = "";
    return row;
}

void readStyle(QVariantMap &clean, const QVariantMap &row) {
    clean["source"] = row["source"].toString().left(64);
    for (const auto *key : {"foreground", "background"})
        if (QColor(row[key].toString()).isValid())
            clean[key] = row[key];
    QFont font;
    if (!row["font"].toString().isEmpty() && font.fromString(row["font"].toString()))
        clean["font"] = font.toString();
}
} // namespace

SensorTrayManager::SensorTrayManager(const QString &file, bool testing, QObject *parent)
    : QObject(parent), settings(file, SettingsStore::format()), testMode(testing) {
    desktopEnabled_ = settings.value("modules/desktop/enabled", false).toBool();
    renderer.ready = [this] { refresh(); };
    pickerJob.onStatus = [this](QString error) {
        if (error.isEmpty() || !pickerActive)
            return;
        // A superseded search can fail after a new one has been queued.
        if (!pickerPending) {
            pickerError = "Could not prepare the sensor list: " + error;
            pickerModelData.replace({});
        }
        preparePicker();
        emit pickerChanged();
    };
    taskbar = new TaskbarIconManager(file, testing, this);
    connect(taskbar, &TaskbarIconManager::openRequested, this, [this] { emit openRequested(true); });
    connect(taskbar, &TaskbarIconManager::desktopActionRequested, this, &SensorTrayManager::desktopActionRequested);
    auto primary = mainDefaults();
    const auto stored =
        QJsonDocument::fromJson(settings.value("tray/main").toByteArray()).object().toVariantMap();
    readStyle(primary, stored);
    primary["sensor"] = stored["sensor"].toString().left(512);
    if (stored["image"].toString().size() <= 1024 * 1024)
        primary["image"] = stored.value("image", "");
    configuration << primary;
    QSet<QString> seen{"main"};
    for (auto value : QJsonDocument::fromJson(settings.value("tray/sensors").toByteArray()).array()) {
        auto row = value.toObject().toVariantMap();
        auto id = row["id"].toString();
        if (id.isEmpty() || id.size() > 512 || seen.contains(id) || configuration.size() >= 65)
            continue;
        auto clean = defaults(id, row["name"].toString().left(255));
        readStyle(clean, row);
        DesktopIconOptions::read(clean, row);
        configuration << clean;
        seen.insert(id);
    }
    refresh();
}

QString SensorTrayManager::compact(const QVariantMap &reading) {
    double number = 0;
    if (!usable(reading, &number))
        return QString::fromUtf8("-");
    if (reading["kind"] == "binary")
        return reading["value"].toBool() ? "On" : "Off";
    if (reading["kind"] == "image")
        return QString::fromUtf8("IMG");
    if (reading["kind"] != "number")
        return reading["value"].toString().left(4);
    const double magnitude = std::abs(number);
    if (magnitude >= 1e12)
        return QString::number(number, 'g', 2);
    for (const auto &suffix :
         {qMakePair(1e9, QString("G")), qMakePair(1e6, QString("M")), qMakePair(1e3, QString("k"))})
        if (magnitude >= suffix.first)
            return QString::number(number / suffix.first, 'f', magnitude / suffix.first < 10 ? 1 : 0) +
                   suffix.second;
    return QString::number(std::round(number) == 0 ? 0 : std::round(number), 'f', 0);
}

QString SensorTrayManager::moduleName(const QString &source) {
    return SensorSearch::moduleName(source);
}

QString SensorTrayManager::tooltip(const QVariantMap &reading) {
    const auto source = moduleName(reading["source"].toString());
    const auto title = (source.isEmpty() ? QString() : source + " / ") +
        (reading["group"].toString().isEmpty() ? QString() : reading["group"].toString() + " / ") +
        reading["name"].toString();
    double number = 0;
    if (!usable(reading, &number))
        return NativeSensorIcon::boundedTip(title, 115) + "\nUnavailable";
    const auto symbol = SensorPresentation::unit(reading);
    QString value;
    if (reading["kind"] == "number") {
        const bool flux = reading["source"] == "flux";
        const bool temperature = symbol == "°C" || symbol == "°F" || symbol == "K";
        // Match SensorsPage.showValue. The f.lux fade setting may be smaller
        // than a hundredth and its original precision is significant.
        if (flux && reading["id"] == "flux_unit_fade") {
            value = QString::number(number, 'g', 15);
        } else {
            const int digits = symbol == "B" || (flux && symbol == "K") ? 0 : temperature ? 1 : 2;
            value = QString::number(number, 'f', digits);
            if (digits == 2) {
                while (value.endsWith('0'))
                    value.chop(1);
                if (value.endsWith('.'))
                    value.chop(1);
            }
            if (value == "-0" || value == "-0.0")
                value.remove(0, 1);
        }
    } else if (reading["kind"] == "binary")
        value = reading["value"].toBool() ? "On" : "Off";
    else if (reading["kind"] == "image")
        // Never put the Base64 payload into a tray tip.
        value = QString::fromUtf8("Image");
    else
        value = reading["value"].toString();
    if (!symbol.isEmpty())
        value += " " + symbol;
    // Windows limits tray tips: keep the formatted reading before a long sensor path.
    return NativeSensorIcon::boundedTip(value + "\n" + title);
}

QImage SensorTrayManager::render(const QString &text, const QVariantMap &style, int size) {
    if (style.contains("sensor") && style["sensor"].toString().isEmpty()) {
        if (style["symbol"] == "grid" && DesktopIconOptions::isDesktop(style)) {
            // Reuse the bundled MDI paths, rasterised by IconRenderer's worker.
            const auto path = DesktopIconLibrary::pathForWorker("mdi:view-grid");
            auto svg = QString("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\"><path fill=\"%1\" d=\"%2\"/></svg>")
                .arg(QColor(style["foreground"].toString()).name(QColor::HexRgb), path).toUtf8();
            QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
            image.fill(QColor(style["background"].toString()));
            QPainter painter(&image);
            painter.setOpacity(QColor(style["foreground"].toString()).alphaF());
            QBuffer buffer(&svg);
            buffer.open(QIODevice::ReadOnly);
            QImageReader reader(&buffer, "SVG");
            reader.setScaledSize(QSize(size, size));
            painter.drawImage(0, 0, reader.read());
            return image;
        }
        QImage image;
        if (!style["image"].toString().isEmpty())
            image.loadFromData(QByteArray::fromBase64(style["image"].toString().toLatin1()), "PNG");
        // QImage reads the ICO's first (small) frame; use the full-resolution source.
        if (image.isNull())
            image.load(":/assets/app-icon.png");
        return image.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(style["background"].toString()));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::TextAntialiasing);
    QFont font;
    font.fromString(style["font"].toString());
    font.setPixelSize(qBound(4, int(font.pointSizeF() * size / 16.0), size));
    while (font.pixelSize() > 4 &&
           (QFontMetricsF(font).horizontalAdvance(text) > size - 1 || QFontMetricsF(font).height() > size)) {
        font.setPixelSize(font.pixelSize() - 1);
    }
    painter.setFont(font);
    painter.setPen(QColor(style["foreground"].toString()));
    painter.drawText(image.rect(), Qt::AlignCenter, text);
    return image;
}

void SensorTrayManager::setReadings(const QVariantList &rows, bool complete) {
    setReadingIndex(indexReadings(rows), complete);
}

QHash<QString, QVariantMap> SensorTrayManager::indexReadings(const QVariantList &rows) {
    QHash<QString, QVariantMap> index;
    index.reserve(rows.size());
    for (const auto &value : rows) {
        const auto row = value.toMap();
        if (!row.value("controlOnly").toBool() && !row.value("id").toString().isEmpty())
            index.insert(row.value("id").toString(), row);
    }
    return index;
}

void SensorTrayManager::setReadingIndex(const QHash<QString, QVariantMap> &rows, bool complete) {
    readings = rows;
    // Keep the full picker index across live icon-only samples while its dialog is open.
    if (complete) {
        choices = rows;
        readingsComplete = true;
    }
    taskbar->setReadingIndex(rows, availableChoices());
    QVariantMap visible;
    for (const auto &id : pickerPreviewIds()) {
        const auto row = rows.value(id);
        visible.insert(id, usable(row) ? tooltip(row).section('\n', 0, 0) : QStringLiteral("Unavailable"));
    }
    if (visible != pickerPreviews) {
        pickerPreviews = std::move(visible);
        emit pickerPreviewsChanged();
    }
    preparePicker();
    refresh();
}

void SensorTrayManager::setPickerViewport(int first, int count) {
    pickerFirst = qMax(0, first);
    pickerCount = qBound(0, count, 128);
}

QSet<QString> SensorTrayManager::pickerPreviewIds() const {
    QSet<QString> ids;
    if (!pickerActive)
        return ids;
    const int first = qMin(pickerFirst, pickerModelData.rowCount());
    const int count = qMin(pickerCount, pickerModelData.rowCount() - first);
    for (int i = first; i < first + count; ++i) {
        const auto row = pickerModelData.data(pickerModelData.index(i), BrowserModel::Row).toMap();
        const auto id = row.value("id").toString();
        if (!id.isEmpty())
            ids.insert(id);
    }
    return ids;
}

void SensorTrayManager::invalidatePickerCatalogue(const QSet<QString> &revoked) {
    readingsComplete = false;
    choices.clear();
    taskbar->setChoices({});
    if (!revoked.isEmpty()) {
        for (const auto &id : revoked)
            readings.remove(id);
        setReadingIndex(readings, false);
    }
    if (pickerActive) {
        ++pickerGeneration;
        pickerPending = true;
        pickerModelData.replace({});
        if (!pickerPreviews.isEmpty()) {
            pickerPreviews.clear();
            emit pickerPreviewsChanged();
        }
        emit pickerChanged();
    }
}

namespace {
QVariantList pickerRows(const QHash<QString, QVariantMap> &readings, const QString &query,
                       const QVariantMap &collapsed) {
    const auto words = query.simplified().toLower().split(' ', Qt::SkipEmptyParts);
    QMap<QString, QMap<QString, QVariantList>> groups;
    for (const auto &row : readings) {
        auto source = row["source"].toString();
        auto group = row["group"].toString();
        if (source.isEmpty())
            source = "Other";
        if (group.isEmpty())
            group = "General";
        const auto label = SensorTrayManager::moduleName(source) + " / " + group + " / " + row["name"].toString();
        if (!words.isEmpty() && !SensorSearch::matches(SensorSearch::textFor(row), row["id"].toString(), words))
            continue;
        groups[source][group].append(
            QVariantMap{{"id", row["id"]},
                        {"name", row["name"]},
                        {"label", label},
                        {"reading", usable(row) ? SensorTrayManager::tooltip(row).section('\n', 0, 0)
                                                : QString("Unavailable")},
                        {"header", false},
                        {"depth", 2}});
    }
    auto key = [](const QJsonArray &parts) {
        return QString::fromUtf8(QJsonDocument(parts).toJson(QJsonDocument::Compact));
    };
    QVariantList result;
    for (auto source = groups.begin(); source != groups.end(); ++source) {
        const auto sourceKey = key({source.key()});
        result.append(QVariantMap{{"header", true},
                                 {"depth", 0},
                                 {"key", sourceKey},
                                 {"name", SensorTrayManager::moduleName(source.key())}});
        if (words.isEmpty() && collapsed.value(sourceKey).toBool())
            continue;
        for (auto group = source.value().begin(); group != source.value().end(); ++group) {
            const auto groupKey = key({source.key(), group.key()});
            result.append(
                QVariantMap{{"header", true}, {"depth", 1}, {"key", groupKey}, {"name", group.key()}});
            if (words.isEmpty() && collapsed.value(groupKey).toBool())
                continue;
            auto &rows = group.value();
            std::sort(rows.begin(), rows.end(), [](const QVariant &a, const QVariant &b) {
                const auto left = a.toMap(), right = b.toMap();
                const int order = left["name"].toString().localeAwareCompare(right["name"].toString());
                return order ? order < 0 : left["id"].toString() < right["id"].toString();
            });
            result.append(rows);
        }
    }
    return result;
}
} // namespace

void SensorTrayManager::searchPicker(const QString &query, const QVariantMap &collapsed) {
    pickerActive = true;
    pickerError.clear();
    taskbar->setChoices(availableChoices());
    pickerQuery = query;
    pickerCollapsed = collapsed;
    pickerPending = true;
    ++pickerGeneration;
    preparePicker();
    emit pickerChanged();
}

void SensorTrayManager::closePicker() {
    pickerActive = false;
    pickerError.clear();
    taskbar->setChoices(readings);
    if (!pickerPreviews.isEmpty()) {
        pickerPreviews.clear();
        emit pickerPreviewsChanged();
    }
    pickerPending = false;
    ++pickerGeneration;
    pickerModelData.replace({});
    emit pickerChanged();
}

void SensorTrayManager::preparePicker() {
    if (!pickerActive || !pickerPending || !readingsComplete || pickerJob.isRunning())
        return;
    pickerPending = false;
    const auto generation = pickerGeneration;
    // Copy-on-write snapshots keep sorting, grouping and text formatting off the GUI thread.
    const auto snapshot = choices;
    const auto query = pickerQuery;
    const auto collapsed = pickerCollapsed;
    pickerJob.submit([snapshot, query, collapsed] { return pickerRows(snapshot, query, collapsed); },
                     [this, generation](QVariantList rows) {
                         // A closed picker or newer search must never receive an older result.
                         if (pickerActive && generation == pickerGeneration) {
                             pickerError.clear();
                             pickerModelData.replace(rows);
                         }
                         preparePicker();
                         emit pickerChanged();
                     });
}

void SensorTrayManager::setContextMenu(QMenu *menu) {
    contextMenu = menu;
}

void SensorTrayManager::attachMainTray(QSystemTrayIcon *icon) {
    mainTray = icon;
    rendered.remove("main");
    refresh();
}

void SensorTrayManager::setSensor(const QString &id, const QString &sensor) {
    if (!availableChoices().contains(sensor)) return;
    for (qsizetype i = 0; i < configuration.size(); ++i) {
        auto entry = configuration[i].toMap();
        if (entry["id"] != id || (id != "main" && !DesktopIconOptions::isDesktop(entry))) continue;
        entry["sensor"] = sensor;
        entry["source"] = availableChoices().value(sensor).value("source");
        entry["image"] = "";
        if (DesktopIconOptions::isDesktop(entry)) entry["symbol"] = "";
        configuration[i] = entry;
        save();
        return;
    }
}

QString SensorTrayManager::selectImageFile() {
    return QFileDialog::getOpenFileName(nullptr, "Choose Icon", {}, "Images (*.png *.ico *.jpg *.jpeg *.bmp)");
}

QVariantMap SensorTrayManager::readImageFile(const QString &path) {
    // File access, decoding, scaling and PNG encoding all run on the image worker.
    if (QFileInfo(path).size() > 32 * 1024 * 1024)
        return {{"error", "Choose an image file smaller than 32 MiB."}};
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto size = reader.size();
    if (!size.isValid() || size.width() > 8192 || size.height() > 8192)
        return {{"error", "Choose a readable image no larger than 8192 × 8192 pixels."}};
    // Formats such as JPEG can decode at the requested size without allocating
    // the full image. Other formats remain bounded by the dimensions above.
    reader.setScaledSize(size.scaled(256, 256, Qt::KeepAspectRatio));
    const auto image = reader.read().scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (image.isNull())
        return {{"error", "This image could not be read. Try a PNG or ICO file."}};
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "PNG"))
        return {{"error", "The icon image could not be prepared."}};
    return {{"image", QString::fromLatin1(bytes.toBase64())}};
}

void SensorTrayManager::chooseImage(const QString &id) {
    const auto editable = std::any_of(configuration.cbegin(), configuration.cend(), [&](const auto &value) {
        return value.toMap()["id"] == id && (id == "main" || DesktopIconOptions::isDesktop(value.toMap()));
    });
    if (!editable || (imageJob && imageJob->isRunning()))
        return;
    const auto path = selectImageFile();
    if (path.isEmpty())
        return;
    if (!imageJob)
        imageJob = std::make_unique<BackgroundWorker>("Tray icon image");
    const auto generation = ++imageGeneration;
    imageJob->onStatus = [this](const QString &error) {
        if (!error.isEmpty()) {
            lastError = "The icon image could not be prepared.";
            emit valuesChanged();
        }
    };
    imageJob->submit([path] { return readImageFile(path); }, [this, id, generation](QVariantMap result) {
        // A reset or a new sensor selection must win over an in-flight import.
        if (generation != imageGeneration)
            return;
        lastError = result["error"].toString();
        emit valuesChanged();
        if (!result.contains("image"))
            return;
        for (qsizetype i = 0; i < configuration.size(); ++i) {
            auto entry = configuration[i].toMap();
            if (entry["id"] != id) continue;
            entry["sensor"] = "";
            if (DesktopIconOptions::isDesktop(entry)) entry["symbol"] = "";
            entry["image"] = result["image"];
            configuration[i] = entry;
            save();
            return;
        }
    });
}

void SensorTrayManager::restoreLogo() {
    configuration[0] = mainDefaults();
    save();
}

void SensorTrayManager::addSelected(const QStringList &ids) {
    QSet<QString> existing;
    for (auto item : configuration)
        existing.insert(item.toMap()["id"].toString());
    bool changed = false;
    for (const auto &id : ids) {
        if (configuration.size() >= 65)
            break;
        if (existing.contains(id) || !availableChoices().contains(id))
            continue;
        configuration << defaults(id, availableChoices().value(id).value("name").toString());
        existing.insert(id);
        changed = true;
    }
    if (changed)
        save();
}

void SensorTrayManager::add(const QString &id) {
    if (!availableChoices().contains(id) || configuration.size() >= 65)
        return;
    for (auto item : configuration)
        if (item.toMap()["id"] == id)
            return;
    const auto reading = availableChoices().value(id);
    auto entry = defaults(id, reading.value("name").toString());
    entry["source"] = reading.value("source");
    configuration << entry;
    save();
}

void SensorTrayManager::remove(const QString &id) {
    for (int i = 1; i < configuration.size(); ++i)
        if (configuration[i].toMap()["id"] == id) {
            configuration.removeAt(i);
            save();
            return;
        }
}

void SensorTrayManager::style(const QString &id, const QString &key, const QVariant &value) {
    for (int i = 0; i < configuration.size(); ++i) {
        auto row = configuration[i].toMap();
        if (row["id"] != id)
            continue;
        row[key] = value;
        configuration[i] = row;
        save();
        return;
    }
}

void SensorTrayManager::setColor(const QString &id, bool background, const QColor &colour) {
    if (colour.isValid())
        style(id, background ? "background" : "foreground", colour.name(QColor::HexArgb));
}

void SensorTrayManager::chooseFont(const QString &id) {
    for (auto item : configuration) {
        auto row = item.toMap();
        if (row["id"] != id)
            continue;
        QFont font;
        font.fromString(row["font"].toString());
        bool ok = false;
        auto chosen = QFontDialog::getFont(&ok, font, nullptr, "Tray Sensor Font");
        if (ok)
            style(id, "font", chosen.toString());
        return;
    }
}

void SensorTrayManager::resetStyle(const QString &id) {
    for (int i = 0; i < configuration.size(); ++i)
        if (configuration[i].toMap()["id"] == id) {
            auto row = configuration[i].toMap();
            const auto clean = defaults(id, row["name"].toString());
            for (const auto *key : {"foreground", "background", "font"})
                row[key] = clean[key];
            configuration[i] = row;
            save();
            return;
        }
}

void SensorTrayManager::save() {
    ++imageGeneration;
    settings.setValue(
        "tray/main",
        QJsonDocument(QJsonObject::fromVariantMap(configuration[0].toMap())).toJson(QJsonDocument::Compact));
    settings.setValue(
        "tray/sensors",
        QJsonDocument(QJsonArray::fromVariantList(configuration.mid(1))).toJson(QJsonDocument::Compact));
    rendered.clear();
    refresh();
    emit configurationChanged();
}

void SensorTrayManager::refresh() {
    QSet<QString> keep;
    QVariantMap next;
    for (auto item : configuration) {
        auto s = item.toMap();
        const auto id = s["id"].toString();
        const bool desktop = DesktopIconOptions::isDesktop(s);
        const bool active = !desktop || desktopEnabled_;
        if (active) keep.insert(id);
        const auto sensor = s.value("sensor", id).toString();
        auto row = readings.value(sensor, {{"name", s["name"]}, {"source", s["source"]}, {"available", false}});
        auto text = sensor.isEmpty() ? QString() : compact(row),
             tip = sensor.isEmpty() ? (desktop ? s["name"].toString() : mainToolTip) : tooltip(row);
        if (desktop) tip += "\n" + DesktopIconOptions::description(s);
        QString preview;
        auto *icon = icons.value(id);
        if (active && id != "main" && !testMode && !icon) {
            icon = new NativeSensorIcon(settings.fileName(), id, this);
            icons[id] = icon;
            icon->activated = [this, id, lastClick = QElapsedTimer{}](auto reason) mutable {
                if (reason == QSystemTrayIcon::Context && contextMenu)
                    popupWhatTrayMenu(contextMenu);
                else if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                    // A native double-click also sends select notifications. Run
                    // one action, so Toggle cannot hide and immediately reopen.
                    if (lastClick.isValid() && lastClick.elapsed() < QApplication::doubleClickInterval()) return;
                    lastClick.start();
                    activate(id);
                }
            };
            // Register in configuration order, before asynchronous artwork completes.
            // Keep this GUID/notification entry alive when replacing its pixels.
            icon->setIcon(QIcon(":/assets/app-icon.ico"));
            icon->setToolTip(tip);
            icon->show();
            icon->statusChanged = [this] { refresh(); };
        }
        const auto sizes = id == "main" ? QList<int>{16, 24, 32, 48, 64, 128, 256} : QList<int>{16, 32, 48};
        const auto artwork = renderer.get({id, text, s, sizes, browsing});
        if (artwork) {
            preview = artwork->preview;
            const bool hasTarget = icon || (id == "main" && mainTray);
            if (hasTarget && (!rendered.contains(id) || rendered.value(id) != artwork->request.text)) {
                QIcon image;
                for (const auto &pixels : artwork->images)
                    image.addPixmap(QPixmap::fromImage(pixels));
                if (icon)
                    icon->setIcon(image);
                if (id == "main" && mainTray)
                    mainTray->setIcon(sensor.isEmpty() && s["image"].toString().isEmpty()
                                          ? QIcon(":/assets/app-icon.ico")
                                          : image);
                rendered[id] = artwork->request.text;
            }
        }
        if (id == "main" && mainTray && mainTray->toolTip() != tip)
            mainTray->setToolTip(tip);
        if (icon) {
            if (icon->toolTip() != tip)
                icon->setToolTip(tip);
            if (active && !icon->isVisible() && !icon->icon().isNull())
                icon->show();
        }
        next[id] = QVariantMap{{"text", text},
                               {"module", sensor.isEmpty() ? QString() : moduleName(row["source"].toString())},
                               {"tooltip", tip},
                               {"preview", preview},
                               {"error", !active ? QString("Enable WHAT Desktop in Modules to use this icon.") : icon ? icon->error() : QString{}}};
    }
    for (const auto &id : icons.keys())
        if (!keep.contains(id)) {
            auto *icon = icons.take(id);
            icon->hide();
            icon->deleteLater();
            rendered.remove(id);
        }
    QSet<QString> saved;
    for (const auto &entry : configuration) saved.insert(entry.toMap()["id"].toString());
    renderer.retain(saved);
    if (displayValues != next) {
        displayValues = next;
        emit valuesChanged();
    }
}

QVariantList SensorTrayManager::desktopActions() const { return DesktopIconOptions::actions(); }
void SensorTrayManager::setDesktopEnabled(bool enabled) {
    if (desktopEnabled_ == enabled) return;
    desktopEnabled_ = enabled;
    taskbar->setDesktopEnabled(enabled);
    refresh();
    emit desktopEnabledChanged();
}
QString SensorTrayManager::addDesktop() {
    if (!desktopEnabled_ || configuration.size() >= 65) return {};
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto entry = defaults(id, "WHAT Desktop");
    DesktopIconOptions::initialise(entry);
    configuration << entry;
    save();
    return id;
}
void SensorTrayManager::setDesktopAction(const QString &id, const QString &action) {
    if (!DesktopIconOptions::validAction(action)) return;
    for (const auto &value : configuration)
        if (value.toMap()["id"] == id && DesktopIconOptions::isDesktop(value.toMap())) {
            style(id, "action", action);
            return;
        }
}
void SensorTrayManager::restoreDesktopGrid(const QString &id) {
    for (qsizetype i = 0; i < configuration.size(); ++i) {
        auto entry = configuration[i].toMap();
        if (entry["id"] != id || !DesktopIconOptions::isDesktop(entry)) continue;
        entry["sensor"] = "";
        entry["source"] = "";
        entry["image"] = "";
        entry["symbol"] = "grid";
        configuration[i] = entry;
        save();
        return;
    }
}
void SensorTrayManager::activate(const QString &id) {
    for (const auto &value : configuration) {
        const auto entry = value.toMap();
        if (entry["id"] != id) continue;
        if (DesktopIconOptions::isDesktop(entry)) {
            if (desktopEnabled_) emit desktopActionRequested(DesktopIconOptions::action(entry));
        } else emit openRequested(false);
        return;
    }
}

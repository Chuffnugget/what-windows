#include "app/SettingsStore.h"
#include "Controller.h"
#include "ConfigurationFile.h"
#include "ExportDestination.h"
#include "modules/desktop/WhatDesktop.h"
#include <QFileDialog>
#include <QFile>
#include <QFutureWatcher>
#include <QPointer>
#include <QtConcurrent>

bool Controller::configurationImportPending() const {
    return QFile::exists(settings.fileName() + ".import.yaml");
}

void Controller::exportConfiguration() {
    if (configurationBusy)
        return;
    const QPointer<Controller> guard(this);
    const auto path = QFileDialog::getSaveFileName(nullptr, "Export WHAT configuration", "WHAT-config.yaml",
                                                   "WHAT configuration (*.yaml)");
    if (guard) exportConfigurationTo(path);
}

void Controller::exportConfigurationTo(const QString &path) {
    if (configurationBusy || path.isEmpty())
        return;
    const auto profilePath = settings.fileName();
    configurationBusy = true;
    emit configurationStateChanged();
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        const auto error = watcher->isCanceled() ? QString("Desktop closed before export. Try again.") : watcher->result();
        configurationBusy = false;
        emit configurationStateChanged();
        emit configurationResult(error.isEmpty() ? "Configuration exported. Keep it private. It can contain "
                                                   "addresses, sensor names, dashboard text and action parameters."
                                                 : error);
        watcher->deleteLater();
    });
    watcher->setFuture(desktop->flushForExport().then(QtFuture::Launch::Async, [path, profilePath](bool saved) {
        if (!saved) return QString("Could not save Desktop profiles. Export cancelled.");
        if (ExportDestination::isWorkingFile(path, QFileInfo(profilePath).absolutePath() + "/desktop"))
            return QString("WHAT uses that location for its settings. Choose another destination for the backup.");
        QSettings profile(profilePath, SettingsStore::format());
        QString error;
        const auto values = ConfigurationFile::snapshot(profile, &error);
        if (!error.isEmpty()) return error;
        const auto data = ConfigurationFile::encode(values);
        if (profile.status() != QSettings::NoError)
            return QString("Could not read the current configuration.");
        return ConfigurationFile::write(path, data);
    }));
}

void Controller::previewConfiguration() {
    if (configurationBusy)
        return;
    const QPointer<Controller> guard(this);
    configurationDraft = {};
    const auto path = QFileDialog::getOpenFileName(nullptr, "Import WHAT configuration", {},
                                                   "WHAT configuration (*.yaml *.yml)");
    if (!guard || path.isEmpty() || configurationBusy)
        return;
    configurationBusy = true;
    emit configurationStateChanged();
    auto *watcher = new QFutureWatcher<ConfigurationFile::Result>(this);
    connect(watcher, &QFutureWatcher<ConfigurationFile::Result>::finished, this, [this, watcher] {
        const auto result = watcher->result();
        configurationBusy = false;
        emit configurationStateChanged();
        if (!result.error.isEmpty())
            emit configurationResult(result.error);
        else {
            configurationDraft = result.values;
            emit configurationPreview(result.preview, result.preferencesPreview);
        }
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([path] { return ConfigurationFile::read(path); }));
}

void Controller::stageConfiguration(bool includePermissions) {
    if (configurationBusy || configurationDraft.isEmpty())
        return;
    const auto values = ConfigurationFile::forImport(configurationDraft, includePermissions);
    if (values.isEmpty()) {
        emit configurationResult("No settings selected for import.");
        return;
    }
    configurationBusy = true;
    emit configurationStateChanged();
    // Startup applies this file before creating modules. Applying here would mix new
    // permissions with already-running workers and leave the live profile half changed.
    const auto path = settings.fileName() + ".import.yaml";
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        const auto error = watcher->result();
        configurationBusy = false;
        if (error.isEmpty())
            configurationDraft = {};
        emit configurationStateChanged();
        emit configurationResult(error.isEmpty()
                                     ? "Import queued. Quit WHAT from the tray and reopen it to apply. "
                                       "Changes to these settings before restarting will be replaced."
                                     : error);
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run(
        [path, values] { return ConfigurationFile::write(path, ConfigurationFile::encode(values)); }));
}

void Controller::cancelConfigurationImport() {
    if (configurationBusy)
        return;
    configurationDraft = {};
    const auto path = settings.fileName() + ".import.yaml";
    const auto cancelled = !QFile::exists(path) || QFile::remove(path);
    emit configurationStateChanged();
    emit configurationResult(cancelled
                                 ? "Pending import cancelled."
                                 : "Could not remove the pending import.");
}

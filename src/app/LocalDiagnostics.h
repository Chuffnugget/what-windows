#pragma once
#include "CrashDiagnostics.h"
#include "DiagnosticReport.h"
#include "core/BackgroundWorker.h"
#include <QTimer>
#include <utility>
#include <windows.h>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSysInfo>
#include <openssl/crypto.h>

// Activity is redacted and written off the GUI thread; crash capture is native.
class LocalDiagnostics {
public:
    explicit LocalDiagnostics(QString directory) : folder(std::move(directory)) {
        timer.setInterval(200);
        QObject::connect(&timer, &QTimer::timeout, &timer, [this] { flushActivity(); });
    }

    void event(QString module, QString message) {
        if (!active || pending.size() >= 256)
            return;
        pending.append({module, message, GetCurrentThreadId()});
        if (message.contains("fail", Qt::CaseInsensitive) || message.contains("error", Qt::CaseInsensitive))
            flushActivity();
    }

    bool setDumpsEnabled(bool enabled) {
        return dumps.set(folder + "/dumps.enabled", enabled && active);
    }

    ~LocalDiagnostics() {
        flushActivity();
        if (active) {
            append("session_closed_cleanly\n");
            CrashDiagnostics::restore();
        }
        timer.stop();
        session.reset(); // Queued writes retain and close the handle off the GUI.
    }

    bool setEnabled(bool enabled) {
        if (!enabled) {
            if (active) {
                active = false;
                timer.stop();
                CrashDiagnostics::restore();
                append("logging_disabled\n");
            }
            pending.clear();
            // A previous session may have left markers behind. Always try both, even on retry.
            const bool loggedOff = logging.set(folder + "/logging.enabled", false);
            const bool dumpsOff = setDumpsEnabled(false);
            return loggedOff && dumpsOff;
        }
        if (active)
            return true;
        if (folder.isEmpty() || folder.size() >= 2048 || !QDir().mkpath(folder) || !setDumpsEnabled(false) ||
            !logging.set(folder + "/logging.enabled", true))
            return false;
        if (!session) {
            QDir dir(folder);
            const auto files = dir.entryList({"session-*.log"}, QDir::Files, QDir::Name);
            for (int i = 0; i < files.size() - 4; ++i)
                dir.remove(files[i]);
            const auto path = folder + "/session-" +
                              QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz") + ".log";
            const auto file =
                CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), FILE_APPEND_DATA, FILE_SHARE_READ,
                            nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) {
                logging.set(folder + "/logging.enabled", false);
                return false;
            }
            session = std::make_shared<Session>(file);
            const auto crashFiles = dir.entryList({"crash-*.txt"}, QDir::Files, QDir::Name);
            for (int i = 0; i < crashFiles.size() - 10; ++i) {
                dir.remove(crashFiles[i]);
                dir.remove(QString(crashFiles[i]).replace(".txt", ".dmp"));
            }
            if (QFileInfo(folder + "/activity.log").size() >= 4 * 1024 * 1024) {
                QFile::remove(folder + "/activity.previous.log");
                QFile::rename(folder + "/activity.log", folder + "/activity.previous.log");
            }
        }
        CrashDiagnostics::initialize(reinterpret_cast<LPCWSTR>(folder.utf16()), "WHAT",
                                     QCoreApplication::applicationVersion().toUtf8().constData());
        active = true;
        timer.start();
        QJsonObject versions{{"WHAT", QCoreApplication::applicationVersion()},
                             {"Qt", qVersion()},
                             {"Windows", QSysInfo::kernelVersion()},
                             {"architecture", QSysInfo::currentCpuArchitecture()},
                             {"OpenSSL", OpenSSL_version(OPENSSL_VERSION)}};
        append("logging_enabled\n" + QJsonDocument(versions).toJson(QJsonDocument::Compact) + "\n");
        return true;
    }

    void snapshot(const QJsonObject &safeState) {
        if (!active)
            return;
        append(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + " " +
               QJsonDocument(safeState).toJson(QJsonDocument::Compact) + "\n");
    }

private:
    struct Session {
        explicit Session(HANDLE value) : file(value) {}

        ~Session() {
            CloseHandle(file);
        }

        HANDLE file;
    };

    void append(const QByteArray &bytes) {
        constexpr quint64 limit = 256 * 1024;
        if (!session || written >= limit)
            return;
        const auto bounded = bytes.left(qsizetype(limit - written));
        written += quint64(bounded.size()); // Bound queued bytes as well as disk usage.
        sessionWorker.post([state = session, bounded] {
            DWORD count = 0;
            WriteFile(state->file, bounded.constData(), DWORD(bounded.size()), &count, nullptr);
            FlushFileBuffers(state->file);
        });
    }

    // Helpers check these files on every write. Keep the lifetime tied to this process so a
    // forced shutdown cannot leave an opt-in behind. Never follow links or replace a directory.
    struct PolicyFile {
        HANDLE handle = INVALID_HANDLE_VALUE;
        PolicyFile() = default;
        PolicyFile(const PolicyFile &) = delete;
        PolicyFile &operator=(const PolicyFile &) = delete;
        ~PolicyFile() { close(); }

        void close() {
            if (handle != INVALID_HANDLE_VALUE)
                CloseHandle(std::exchange(handle, INVALID_HANDLE_VALUE));
        }

        bool set(const QString &path, bool enable) {
            if (enable && handle != INVALID_HANDLE_VALUE)
                return true;
            close();
            const auto file = reinterpret_cast<LPCWSTR>(path.utf16());
            const auto attributes = GetFileAttributesW(file);
            if (attributes != INVALID_FILE_ATTRIBUTES) {
                if ((attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
                    !DeleteFileW(file))
                    return false;
            } else {
                const auto error = GetLastError();
                if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
                    return false;
            }
            if (!enable)
                return true;
            handle = CreateFileW(file, GENERIC_WRITE | DELETE, FILE_SHARE_READ, nullptr, CREATE_NEW,
                                 FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
            return handle != INVALID_HANDLE_VALUE;
        }
    };

    void flushActivity() {
        if (activityWorker.isRunning() || pending.isEmpty())
            return;
        const auto batch = std::exchange(pending, {});
        const auto directory = folder.toStdWString();
        activityWorker.submit(
            [batch, directory] {
                for (const auto &entry : batch) {
                    const auto safe = DiagnosticReport::activity(entry.message).toUtf8();
                    const auto level = entry.message.contains("fail", Qt::CaseInsensitive) ||
                                               entry.message.contains("error", Qt::CaseInsensitive) ||
                                               entry.message.contains("reject", Qt::CaseInsensitive)
                                           ? "ERROR"
                                           : "INFO";
                    CrashDiagnostics::appendAt(directory.c_str(), entry.module.toUtf8().constData(), level,
                                               safe.constData(), entry.thread);
                }
                return true;
            },
            [](bool) {});
    }

    // Destroy the markers after workers have drained any accepted writes on a clean exit.
    PolicyFile logging, dumps;
    QTimer timer;
    BackgroundWorker activityWorker{"Diagnostic activity writer"};

    struct Entry {
        QString module, message;
        DWORD thread;
    };

    QList<Entry> pending;
    bool active = false;
    QString folder;
    quint64 written = 0;
    std::shared_ptr<Session> session;
    BackgroundWorker sessionWorker{"Diagnostic session writer"};
};

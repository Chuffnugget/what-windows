#include "SoftwareVersions.h"
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSettings>
#include <QSet>
#include <iterator>
#include <windows.h>
#include <tlhelp32.h>

namespace {
QString fileVersion(const QString &path) {
    if (path.isEmpty())
        return {};
    const auto native = path.toStdWString();
    DWORD ignored = 0;
    const auto size = GetFileVersionInfoSizeW(native.c_str(), &ignored);
    if (!size || size > 1024 * 1024)
        return {};
    QByteArray bytes(size, '\0');
    if (!GetFileVersionInfoW(native.c_str(), 0, size, bytes.data()))
        return {};
    VS_FIXEDFILEINFO *info = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(bytes.data(), L"\\", reinterpret_cast<void **>(&info), &length) ||
        length < sizeof(*info) || info->dwSignature != 0xfeef04bd)
        return {};
    return QString("%1.%2.%3.%4")
        .arg(HIWORD(info->dwFileVersionMS))
        .arg(LOWORD(info->dwFileVersionMS))
        .arg(HIWORD(info->dwFileVersionLS))
        .arg(LOWORD(info->dwFileVersionLS));
}
QJsonObject scan(const QMap<QString, QString> &knownPaths, QSet<QString> *running = nullptr,
                 QSet<QString> *found = nullptr) {
    QMap<QString, QString> paths = knownPaths;
    QMap<QString, QString> processes{{"beacn.exe", "BEACN app"},
                                           {"core temp.exe", "Core Temp app"},
                                           {"coretemp.exe", "Core Temp app"},
                                           {"obs64.exe", "OBS Studio app"},
                                           {"obs32.exe", "OBS Studio app"},
                                           {"flux.exe", "f.lux app"},
                                           {"hwinfo64.exe", "HWiNFO app"},
                                           {"hwinfo32.exe", "HWiNFO app"},
                                           {"hwinfo_arm64.exe", "HWiNFO app"},
                                           {"icue.exe", "iCUE app"},
                                           {"wallpaper32.exe", "Wallpaper Engine app"},
                                           {"wallpaper64.exe", "Wallpaper Engine app"}};
    if (running) {
        for (const auto name : {"voicemeeter", "voicemeeterpro", "voicemeeter8"}) {
            processes[QString(name) + ".exe"] = "Voicemeeter app";
            processes[QString(name) + "_x64.exe"] = "Voicemeeter app";
        }
    }
    const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        for (bool more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
            const auto label = processes.value(QString::fromWCharArray(entry.szExeFile).toLower());
            if (label.isEmpty())
                continue;
            if (running) running->insert(label);
            const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, entry.th32ProcessID);
            if (!process)
                continue;
            wchar_t path[32768];
            DWORD length = DWORD(std::size(path));
            if (QueryFullProcessImageNameW(process, 0, path, &length))
                paths[label] = QString::fromWCharArray(path, length);
            CloseHandle(process);
        }
        CloseHandle(snapshot);
    }
    QJsonObject result;
    for (auto it = paths.cbegin(); it != paths.cend(); ++it) {
        const auto version = fileVersion(it.value());
        if (!version.isEmpty())
            result[it.key()] = version;
    }
    // Closed applications may still publish their installed version in the uninstall registry.
    QMap<QString, QString> products{{"BEACN", "BEACN app"},
                                          {"Core Temp", "Core Temp app"},
                                          {"OBS Studio", "OBS Studio app"},
                                          {"f.lux", "f.lux app"},
                                          {"HWiNFO", "HWiNFO app"},
                                          {"CORSAIR iCUE", "iCUE app"},
                                          {"Wallpaper Engine", "Wallpaper Engine app"}};
    if (found) {
        products["Voicemeeter"] = "Voicemeeter app";
        products["VB-Audio VoiceMeeter"] = "Voicemeeter app";
        products["NVIDIA Graphics Driver"] = "NVIDIA driver";
    }
    const QRegularExpression numericVersion("^[0-9]+(?:\\.[0-9]+){1,3}$");
    for (const auto &root :
         {"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
          "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
          "HKEY_LOCAL_MACHINE\\Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall"}) {
        QSettings registry(QString::fromLatin1(root), QSettings::NativeFormat);
        for (const auto &key : registry.childGroups()) {
            const auto name = registry.value(key + "/DisplayName").toString();
            for (auto product = products.cbegin(); product != products.cend(); ++product) {
                if (result.contains(product.value()) || !SoftwareVersions::matchesInstalledProduct(name, product.key()))
                    continue;
                if (found) found->insert(product.value());
                const auto version = registry.value(key + "/DisplayVersion").toString();
                if (numericVersion.match(version).hasMatch())
                    result[product.value()] = version;
            }
        }
    }
    return result;
}

bool sharedMemory(const wchar_t *name) {
    const auto mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, name);
    if (!mapping) return false;
    CloseHandle(mapping);
    return true;
}
} // namespace

bool SoftwareVersions::matchesInstalledProduct(const QString &name, const QString &product) {
    if (!name.startsWith(product, Qt::CaseInsensitive))
        return false;
    if (product != "BEACN" && product != "Core Temp" && product != "HWiNFO" && product != "CORSAIR iCUE")
        return true;
    // Keep version, architecture and edition suffixes. A separately installed
    // driver or plug-in must not supply the main application's version.
    static const QRegularExpression companion(
        QStringLiteral(R"(\b(?:drivers?|gadgets?|plug[- ]?ins?|add[- ]?ons?|widgets?|extensions?)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    return !companion.match(name, product.size()).hasMatch();
}

QJsonObject SoftwareVersions::installed(const QMap<QString, QString> &knownPaths) {
    // Each persistent diagnostics worker has its own cache. No GUI thread waits on a scan or mutex.
    thread_local QElapsedTimer age;
    thread_local QMap<QString, QString> previousPaths;
    thread_local QJsonObject cached;
    if (age.isValid() && age.elapsed() < 60000 && previousPaths == knownPaths)
        return cached;
    previousPaths = knownPaths;
    cached = scan(knownPaths);
    age.restart();
    return cached;
}

QVariantMap SoftwareVersions::obsWebSocketSettings(const QString &folder) {
    // Newer OBS versions moved these settings into user.ini. Only return
    // recognised non-secret options, even when the server uses authentication.
    QVariantMap result;
    const auto accept = [&](int port, const QString &enabled, const QString &auth) {
        if (port > 0 && port <= 65535) result["port"] = port;
        if (enabled == "true" || enabled == "false") result["server"] = enabled == "true";
        if (auth == "true" || auth == "false") result["auth"] = auth == "true";
    };
    if (folder.isEmpty()) return result;
    for (const auto file : {"user.ini", "global.ini"}) {
        const QString path = QDir(folder).filePath(file);
        const QFileInfo info(path);
        if (!info.isFile() || info.size() > 1024 * 1024) continue;
        QSettings config(path, QSettings::IniFormat);
        config.beginGroup("OBSWebSocket");
        const auto port = config.value("ServerPort").toInt();
        const auto enabled = config.value("ServerEnabled").toString().toLower();
        const auto auth = config.value("AuthRequired").toString().toLower();
        if (config.status() != QSettings::NoError) continue;
        accept(port, enabled, auth);
        if (!result.isEmpty()) return result;
    }
    QFile legacy(QDir(folder).filePath("plugin_config/obs-websocket/config.json"));
    if (legacy.open(QIODevice::ReadOnly) && legacy.size() <= 65536) {
        const auto data = legacy.read(65537);
        if (data.size() > 65536 || legacy.error() != QFile::NoError) return {};
        const auto document = QJsonDocument::fromJson(data);
        if (!document.isObject()) return {};
        const auto config = document.object();
        accept(config["server_port"].toInt(), config["server_enabled"].toVariant().toString(),
               config["auth_required"].toVariant().toString());
    }
    return result;
}

QVariantMap SoftwareVersions::wizardModules() {
    QSet<QString> running, found;
    const auto versions = scan({}, &running, &found);
    const QMap<QString, QString> names{{"beacn","BEACN app"}, {"coretemp","Core Temp app"},
        {"obs","OBS Studio app"}, {"flux","f.lux app"}, {"hwinfo","HWiNFO app"}, {"icue","iCUE app"},
        {"wallpaper","Wallpaper Engine app"}, {"voicemeeter","Voicemeeter app"}, {"nvidia","NVIDIA driver"}};
    QVariantMap result;
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        const auto key = it.key();
        QVariantMap item;
        if (key == "obs" && !qEnvironmentVariableIsEmpty("APPDATA"))
            item = obsWebSocketSettings(QDir(qEnvironmentVariable("APPDATA")).filePath("obs-studio"));
        if (key == "hwinfo") item["sharing"] = sharedMemory(L"Global\\HWiNFO_SENS_SM2");
        if (key == "coretemp") item["sharing"] = sharedMemory(L"CoreTempMappingObjectEx")
                                              || sharedMemory(L"CoreTempMappingObject");
        const auto name = it.value();
        item["version"] = versions[name].toString();
        item["running"] = running.contains(name) || item.value("sharing").toBool();
        item["installed"] = found.contains(name) || versions.contains(name) || item["running"].toBool();
        result[key] = item;
    }
    return result;
}

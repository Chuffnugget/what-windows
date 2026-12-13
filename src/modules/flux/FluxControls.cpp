#include "FluxControls.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>
#include <windows.h>

namespace {
// These mappings were verified against the f.lux 4.150 Windows release. The
// undocumented handler and the schedule-slot semantics may change in a new build.
constexpr auto supportedDigest = "b42c47eb477f788bcbdd06aa1a4085e13937572a291cb6447f50abbf7375c407";
constexpr qint64 supportedSize = 1528688;
constexpr UINT showSettings = WM_USER + 100;

struct Action {
    const char *name;
    UINT message;
    WPARAM id;
    WORD modifiers;
    WORD key;
};
constexpr Action actions[] = {
    {"brighter", WM_HOTKEY, 1, MOD_ALT, VK_PRIOR},
    {"dimmer", WM_HOTKEY, 2, MOD_ALT, VK_NEXT},
    {"cooler", WM_HOTKEY, 3, MOD_ALT | MOD_SHIFT, VK_PRIOR},
    {"warmer", WM_HOTKEY, 4, MOD_ALT | MOD_SHIFT, VK_NEXT},
    {"toggle_disable", WM_HOTKEY, 5, MOD_ALT, VK_END},
    {"toggle_darkroom", WM_HOTKEY, 6, MOD_ALT | MOD_SHIFT, VK_END},
    {"toggle_grayscale", WM_HOTKEY, 7, MOD_WIN, VK_END},
    {"open_settings", showSettings, 0, 0, 0},
};

struct CloseNativeHandle {
    void operator()(HANDLE handle) const noexcept { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, CloseNativeHandle>;

QByteArray processUser(HANDLE process) {
    HANDLE rawToken = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &rawToken))
        return {};
    const Handle token(rawToken);
    DWORD required = 0;
    GetTokenInformation(token.get(), TokenUser, nullptr, 0, &required);
    if (!required || required > 65536)
        return {};
    QByteArray buffer(required, Qt::Uninitialized);
    if (!GetTokenInformation(token.get(), TokenUser, buffer.data(), required, &required))
        return {};
    const auto sid = reinterpret_cast<const TOKEN_USER *>(buffer.constData())->User.Sid;
    if (!IsValidSid(sid))
        return {};
    return {static_cast<const char *>(sid), qsizetype(GetLengthSid(sid))};
}

bool sameLogin(HANDLE process, DWORD pid) {
    DWORD session, ours;
    if (!ProcessIdToSessionId(pid, &session) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &ours) || session != ours)
        return false;
    const auto user = processUser(process);
    return !user.isEmpty() && user == processUser(GetCurrentProcess());
}

bool mainWindow(HWND window) {
    // f.lux note windows use the same class and receive different messages.
    if (GetWindow(window, GW_OWNER))
        return false;
    wchar_t type[32]{};
    if (!GetClassNameW(window, type, int(std::size(type))) || wcscmp(type, L"ytWindow") != 0)
        return false;
    wchar_t title[32]{};
    if (!GetWindowTextW(window, title, int(std::size(title))))
        return false;
    return wcscmp(title, L"f.lux") == 0 || wcsncmp(title, L"f.lux:", 6) == 0;
}

QString executablePath(HANDLE process) {
    std::array<wchar_t, 32768> path;
    DWORD length = DWORD(path.size());
    if (!QueryFullProcessImageNameW(process, 0, path.data(), &length))
        return {};
    return QDir::fromNativeSeparators(QString::fromWCharArray(path.data(), int(length)));
}

QString fileVersion(const QString &path) {
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    DWORD unused = 0;
    const DWORD size = GetFileVersionInfoSizeW(native.c_str(), &unused);
    if (!size || size > 1024 * 1024)
        return {};
    QByteArray data(size, Qt::Uninitialized);
    if (!GetFileVersionInfoW(native.c_str(), 0, size, data.data()))
        return {};
    VS_FIXEDFILEINFO *info = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void **>(&info), &length)
        || !info || length < sizeof(*info) || info->dwSignature != VS_FFI_SIGNATURE)
        return {};
    const auto ms = info->dwFileVersionMS, ls = info->dwFileVersionLS;
    return QStringLiteral("%1.%2.%3.%4").arg(HIWORD(ms)).arg(LOWORD(ms)).arg(HIWORD(ls)).arg(LOWORD(ls));
}

enum class Verification { Unreadable, Unsupported, Supported };

Verification verifyImage(const QString &path, const QString &version) {
    if (version.isEmpty())
        return Verification::Unreadable;
    if (version != QStringLiteral("4.150.0.0"))
        return Verification::Unsupported;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return Verification::Unreadable;
    const auto size = file.size();
    if (size < 0 || file.error() != QFileDevice::NoError)
        return Verification::Unreadable;
    if (size != supportedSize)
        return Verification::Unsupported;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file) || file.error() != QFileDevice::NoError || file.pos() != size)
        return Verification::Unreadable;
    return hash.result().toHex() == supportedDigest ? Verification::Supported : Verification::Unsupported;
}

struct Identity {
    DWORD pid = 0;
    FILETIME started{};
    QString version;
    Verification result = Verification::Unreadable;
};

Identity identify(HANDLE process, DWORD pid, const QString &path) {
    FILETIME started{}, exit{}, kernel{}, user{};
    if (!GetProcessTimes(process, &started, &exit, &kernel, &user))
        return {};
    // A running image is immutable. A new process, including PID reuse, must
    // pass verification again. Cache per worker to avoid repeated file reads.
    thread_local Identity cache;
    if (cache.pid == pid && CompareFileTime(&cache.started, &started) == 0)
        return cache;
    Identity id{pid, started, fileVersion(path)};
    id.result = verifyImage(path, id.version);
    // A failed read can recover on the next automatic check or manual Refresh.
    if (id.result != Verification::Unreadable)
        cache = id;
    return id;
}

struct Target {
    HWND window = nullptr;
    DWORD pid = 0;
    Handle process;
    QString version;
    QString status = QStringLiteral("Waiting for the f.lux window in this Windows session.");
    bool running = false;
    bool supported = false;
};

BOOL CALLBACK collectCandidate(HWND window, LPARAM context) {
    if (mainWindow(window))
        reinterpret_cast<std::vector<HWND> *>(context)->push_back(window);
    return TRUE;
}

Target findTarget(bool fixture = false) {
    std::vector<HWND> candidates;
    EnumWindows(collectCandidate, reinterpret_cast<LPARAM>(&candidates));
    Target target;
    for (const HWND window : candidates) {
        DWORD pid = 0;
        if (!GetWindowThreadProcessId(window, &pid) || !pid)
            continue;
        if (fixture && pid != GetCurrentProcessId())
            continue;
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid));
        if (!process || !sameLogin(process.get(), pid))
            continue;
        const auto path = executablePath(process.get());
        bool verifiedFixture = false;
#ifdef WHAT_FLUX_NATIVE_TEST
        verifiedFixture = fixture && pid == GetCurrentProcessId();
#endif
        if (!verifiedFixture && QFileInfo(path).fileName().compare(u"flux.exe", Qt::CaseInsensitive) != 0)
            continue;
        if (target.running) {
            target.supported = false;
            target.status = QStringLiteral("Multiple f.lux windows found. Close the extra instance to use controls.");
            return target;
        }
        const auto identity = verifiedFixture ? Identity{pid, {}, QStringLiteral("fixture"), Verification::Supported}
                                              : identify(process.get(), pid, path);
        target.pid = pid;
        target.window = window;
        target.process = std::move(process);
        target.version = identity.version;
        target.running = true;
        target.supported = identity.result == Verification::Supported;
        switch (identity.result) {
        case Verification::Supported:
            target.status = QStringLiteral("Ready to send f.lux commands.");
            break;
        case Verification::Unsupported:
            target.status = QStringLiteral("This f.lux build has not been verified for controls.");
            break;
        case Verification::Unreadable:
            target.status = QStringLiteral("Could not read the f.lux executable. Select Refresh to try again.");
            break;
        }
    }
    return target;
}

void readSchedule(QJsonObject &state) {
    static constexpr wchar_t preferences[] = L"Software\\Michael Herf\\flux\\Preferences";
    for (const auto &[name, key] : {std::pair{L"Outdoor", "outdoor"}, {L"Indoor", "indoor"}, {L"Late", "late"}}) {
        DWORD kelvin = 0, size = sizeof(kelvin);
        if (RegGetValueW(HKEY_CURRENT_USER, preferences, name, RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6432KEY,
                         nullptr, &kelvin, &size) == ERROR_SUCCESS && kelvin >= 800 && kelvin <= 100000)
            state.insert(QLatin1String(key), int(kelvin));
    }
}

QString dispatchTo(const QString &name, const std::function<bool()> &cancelled, bool fixture) {
    const auto found = std::find_if(std::begin(actions), std::end(actions),
                                    [&](const Action &action) { return name == QLatin1String(action.name); });
    if (found == std::end(actions))
        return QStringLiteral("Unknown f.lux control.");
    if (cancelled && cancelled())
        return QStringLiteral("f.lux control was cancelled.");
    const auto target = findTarget(fixture);
    if (!target.supported)
        return target.status;
    DWORD owner = 0;
    if (WaitForSingleObject(target.process.get(), 0) != WAIT_TIMEOUT ||
        !GetWindowThreadProcessId(target.window, &owner) || owner != target.pid || !mainWindow(target.window))
        return QStringLiteral("The f.lux window closed. Try again after it reopens.");
    if (cancelled && cancelled())
        return QStringLiteral("f.lux control was cancelled.");
    if (!PostMessageW(target.window, found->message, found->id, MAKELPARAM(found->modifiers, found->key))) {
        const auto error = GetLastError();
        if (error == ERROR_ACCESS_DENIED)
            return QStringLiteral("Windows blocked control. Run f.lux and WHAT under the same account and elevation.");
        return QStringLiteral("Windows could not deliver the f.lux command (error %1).").arg(error);
    }
    return {};
}
}

QJsonObject FluxControls::probe() {
    const auto target = findTarget();
    QJsonObject state{{"supported", target.supported}, {"running", target.running},
                      {"version", target.version}, {"status", target.status}};
    readSchedule(state);
    return state;
}

QString FluxControls::dispatch(const QString &name, const std::function<bool()> &cancelled) {
    return dispatchTo(name, cancelled, false);
}

#ifdef WHAT_FLUX_NATIVE_TEST
QString FluxControls::fixtureFileVersion(const QString &path) {
    return identify(GetCurrentProcess(), GetCurrentProcessId(), path).version;
}

QString FluxControls::dispatchToFixture(const QString &name, const std::function<bool()> &cancelled) {
    return dispatchTo(name, cancelled, true);
}
#endif

#include "NvmlReader.h"
#include <QJsonArray>
#include <QCryptographicHash>
#include <QDir>
#include <windows.h>
#include <shlobj.h>
#include <algorithm>

namespace Nvidia {
static QString errorText(const Api &a, int rc) {
    return a.error ? QString::fromUtf8(a.error(rc)).left(256) : QString("NVML error %1").arg(rc);
}

QJsonObject collect(const Api &a, bool *driverLost) {
    const auto checkDriver = [driverLost](int code) {
        if (driverLost && (code == 1 || code == 9 || code == 15 || code == 16))
            *driverLost = true; // NVML uninitialised, driver unloaded, GPU lost or reset required.
    };
    QJsonArray rows, devices;
    QStringList errors;
    if (!a.count || !a.handle || !a.uuid || !a.name)
        return {
            {"connected", false}, {"status", "NVML is missing required query functions"}, {"readings", rows}};
    unsigned count = 0;
    int rc = a.count(&count);
    if (rc != 0)
        return {{"connected", false},
                {"status", "GPU enumeration failed: " + errorText(a, rc)},
                {"readings", rows}};
    char driver[128]{};
    if (a.driver) {
        rc = a.driver(driver, sizeof(driver));
        checkDriver(rc);
        if (rc)
            driver[0] = 0;
    }
    for (unsigned i = 0; i < std::min(count, 64u); ++i) {
        Device gpu = nullptr;
        rc = a.handle(i, &gpu);
        checkDriver(rc);
        if (rc || !gpu) {
            errors << QString("GPU %1: handle unavailable (%2)").arg(i).arg(rc);
            continue;
        }
        char uuid[128]{}, name[128]{};
        rc = a.uuid(gpu, uuid, sizeof(uuid));
        checkDriver(rc);
        if (rc || !uuid[0]) {
            errors << QString("GPU %1: stable UUID unavailable").arg(i);
            continue;
        }
        rc = a.name(gpu, name, sizeof(name));
        checkDriver(rc);
        if (rc)
            strcpy_s(name, "NVIDIA GPU");
        uuid[127] = 0;
        name[127] = 0;
        const QString identity = QString::fromUtf8(uuid), model = QString::fromUtf8(name);
        const QString prefix =
            "nvidia_" +
            QString(QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
        const QString group = model + " [" + identity.right(8) + "]";
        QJsonArray failures, unsupported;
        int supported = 0;
        auto add = [&](QString suffix, QString label, QJsonValue value, QString unit, int result,
                       bool recommended = false) {
            checkDriver(result);
            // Unsupported is not zero. Keep a discovered row unavailable on temporary failures.
            if (result == 3 || result == 13) {
                unsupported.append(label);
                return;
            }
            const bool ok = result == 0;
            if (!ok)
                failures.append(label + ": " + errorText(a, result));
            else
                ++supported;
            rows.append(QJsonObject{{"id", prefix + "_" + suffix},
                                    {"source", "nvidia"},
                                    {"group", group},
                                    {"name", label},
                                    {"value", ok ? value : QJsonValue(QJsonValue::Null)},
                                    {"available", ok},
                                    {"unit", unit},
                                    {"kind", value.isString() ? "text" : "number"},
                                    {"type", 0},
                                    {"state_class", value.isString() ? "" : "measurement"},
                                    {"recommended", recommended}});
        };
        add("model", "GPU model", model, "", 0);
        add("uuid", "GPU UUID", identity, "", 0);
        if (driver[0])
            add("driver", "Driver version", QString::fromUtf8(driver), "", 0);
        unsigned value = 0;
        if (a.temperature) {
            rc = a.temperature(gpu, 0, &value);
            add("temperature", "GPU temperature", double(value), QString::fromUtf8("°C"), rc, true);
        }
        Utilization utilization{};
        if (a.utilization) {
            rc = a.utilization(gpu, &utilization);
            add("utilization", "GPU utilisation", double(utilization.gpu), "%", rc, true);
            add("memory_activity", "Memory controller utilisation", double(utilization.memory), "%", rc);
        }
        Memory memory{};
        if (a.memory) {
            rc = a.memory(gpu, &memory);
            add("memory_total", "VRAM total", double(memory.total), "B", rc);
            add("memory_used", "VRAM used", double(memory.used), "B", rc, true);
            add("memory_free", "VRAM free", double(memory.free), "B", rc);
        }
        if (a.fan) {
            rc = a.fan(gpu, &value);
            add("fan", "Fan speed", double(value), "%", rc);
        }
        if (a.power) {
            rc = a.power(gpu, &value);
            add("power", "GPU power", value / 1000.0, "W", rc, true);
        }
        if (a.powerLimit) {
            rc = a.powerLimit(gpu, &value);
            add("power_limit", "Power limit", value / 1000.0, "W", rc);
        }
        if (a.clock) {
            rc = a.clock(gpu, 0, &value);
            add("graphics_clock", "Graphics clock", double(value), "MHz", rc);
            rc = a.clock(gpu, 2, &value);
            add("memory_clock", "Memory clock", double(value), "MHz", rc);
        }
        unsigned period = 0;
        if (a.encoder) {
            rc = a.encoder(gpu, &value, &period);
            add("encoder", "Encoder utilisation", double(value), "%", rc);
        }
        if (a.decoder) {
            rc = a.decoder(gpu, &value, &period);
            add("decoder", "Decoder utilisation", double(value), "%", rc);
        }
        devices.append(QJsonObject{{"uuid", identity},
                                   {"name", model},
                                   {"readings", supported},
                                   {"errors", failures},
                                   {"unsupported", unsupported}});
    }
    return {{"connected", !devices.isEmpty()},
            {"driver_version", QString::fromUtf8(driver, int(strnlen(driver, sizeof(driver))))},
            {"status", devices.isEmpty() ? "No accessible NVIDIA GPUs"
                                         : QString("Connected: %1 NVIDIA GPU(s)").arg(devices.size())},
            {"devices", devices},
            {"errors", QJsonArray::fromStringList(errors)},
            {"readings", rows}};
}

static Driver loadDriver() {
    // Absolute driver paths only; never search the current directory or PATH.
    wchar_t system[MAX_PATH]{};
    GetSystemDirectoryW(system, MAX_PATH);
    QStringList paths{QString::fromWCharArray(system) + "/nvml.dll"};
    PWSTR program = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &program))) {
        paths << QString::fromWCharArray(program) + "/NVIDIA Corporation/NVSMI/nvml.dll";
        CoTaskMemFree(program);
    }
    HMODULE library = nullptr;
    QString loaded;
    for (const auto &path : paths) {
        library = LoadLibraryExW(reinterpret_cast<LPCWSTR>(path.utf16()), nullptr,
                                 LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (library) {
            loaded = path;
            break;
        }
    }
    if (!library)
        return {};
    Driver driver;
    driver.path = loaded;
    driver.unload = [library] { FreeLibrary(library); };
    driver.init = reinterpret_cast<int (*)()>(GetProcAddress(library, "nvmlInit_v2"));
    driver.shutdown = reinterpret_cast<int (*)()>(GetProcAddress(library, "nvmlShutdown"));
    auto &api = driver.api;
#define RESOLVE(field, symbol)                                                                               \
    api.field = reinterpret_cast<decltype(api.field)>(GetProcAddress(library, symbol))
    RESOLVE(count, "nvmlDeviceGetCount_v2");
    RESOLVE(handle, "nvmlDeviceGetHandleByIndex_v2");
    RESOLVE(name, "nvmlDeviceGetName");
    RESOLVE(uuid, "nvmlDeviceGetUUID");
    RESOLVE(driver, "nvmlSystemGetDriverVersion");
    RESOLVE(temperature, "nvmlDeviceGetTemperature");
    RESOLVE(utilization, "nvmlDeviceGetUtilizationRates");
    RESOLVE(memory, "nvmlDeviceGetMemoryInfo");
    RESOLVE(fan, "nvmlDeviceGetFanSpeed");
    RESOLVE(power, "nvmlDeviceGetPowerUsage");
    RESOLVE(powerLimit, "nvmlDeviceGetPowerManagementLimit");
    RESOLVE(clock, "nvmlDeviceGetClockInfo");
    RESOLVE(encoder, "nvmlDeviceGetEncoderUtilization");
    RESOLVE(decoder, "nvmlDeviceGetDecoderUtilization");
    RESOLVE(error, "nvmlErrorString");
#undef RESOLVE
    return driver;
}

Session::Session() : Session(&Nvidia::loadDriver) {}
Session::~Session() { reset(); }

void Session::reset() {
    if (initialized)
        driver.shutdown();
    if (driver.unload)
        driver.unload();
    initialized = false;
    driver = {};
    retry.invalidate();
    lastRecovery.invalidate();
    lastFailure = {};
}

QJsonObject Session::read() {
    if (retry.isValid() && retry.elapsed() < 15000)
        return lastFailure;
    QJsonObject result;
    if (!initialized) {
        driver = loadDriver();
        QString error;
        if (!driver.unload)
            error = "NVIDIA driver NVML library unavailable; install or update the NVIDIA graphics driver";
        else if (!driver.init || !driver.shutdown)
            error = "NVML initialization functions missing";
        else if (const int rc = driver.init())
            error = "NVML initialization failed: " + errorText(driver.api, rc);
        else
            initialized = true;
        if (!error.isEmpty())
            result = {{"connected", false}, {"status", error}, {"readings", QJsonArray{}}};
    }
    bool driverLost = false;
    if (initialized) {
        result = collect(driver.api, &driverLost);
        result["library"] = driver.path;
    }
    if (!result["connected"].toBool()) {
        reset();
        lastFailure = result;
        retry.start();
    } else if (driverLost && (!lastRecovery.isValid() || lastRecovery.elapsed() >= 15000)) {
        // A lost GPU should not freeze the readings from another healthy GPU.
        reset();
        lastRecovery.start();
    }
    return result;
}

QJsonObject read() {
    Session session;
    return session.read();
}
} // namespace Nvidia

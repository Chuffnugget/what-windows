#include "VoicemeeterButtons.h"

#include <limits>
#include <utility>

namespace {
constexpr wchar_t receiverClass[] = L"WHAT.Voicemeeter.CustomButtons";
QJsonObject failure(const QString &error) {
    return {{"ok", false}, {"error", error}};
}
}

VoicemeeterButtons::~VoicemeeterButtons() {
    disconnect(nullptr);
}

LRESULT CALLBACK VoicemeeterButtons::windowProc(HWND window, UINT message, WPARAM command, LPARAM state) {
    if (message == WM_NCCREATE) {
        const auto *create = reinterpret_cast<const CREATESTRUCTW *>(state);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    if (message == WM_COMMAND && command && (state == 0 || state == 1)) {
        auto *self = reinterpret_cast<VoicemeeterButtons *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (self) {
            for (int i = 0; i < int(self->commandIds.size()); ++i) {
                if (command != WPARAM(self->commandIds[i])) continue;
                if (self->events.size() == 64) {
                    self->events.removeFirst();
                    if (self->dropped < std::numeric_limits<int>::max()) ++self->dropped;
                }
                self->events.append(QJsonObject{{"index", i}, {"state", state != 0}});
                return 0;
            }
        }
    }
    return DefWindowProcW(window, message, command, state);
}

bool VoicemeeterButtons::createReceiver() {
    if (receiver) return true;
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.lpszClassName = receiverClass;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    receiver = CreateWindowExW(0, receiverClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, this);
    return receiver != nullptr;
}

QJsonObject VoicemeeterButtons::execute(Set set, const QJsonObject &args) {
    if (args.value("op") == "custom_events" && args.size() == 1) {
        const QJsonObject value{{"events", std::exchange(events, QJsonArray{})}, {"dropped", std::exchange(dropped, 0)}};
        return {{"ok", true}, {"value", value}};
    }
    const auto index = args.value("index").toInt(-1);
    const auto type = args.value("type").toInt(-2);
    const auto state = args.value("state").toInt(-2);
    auto label = args.value("label").toString();
    if (args.size() != 5 || args.value("op") != "custom_button" || index < 0 || index > 1 ||
        type < -1 || type > 2 || state < -1 || state > 1 || !args.value("label").isString() ||
        label.size() > 32 || label.contains(QChar::Null))
        return failure("Invalid Potato custom button settings.");
    if (!set) return failure("The installed Remote API does not support custom buttons.");
    if (!receiver && type >= 0 && !createReceiver()) return failure("Windows could not create the button event receiver.");
    auto &currentId = commandIds[index];
    if (!currentId && type == -1) return {{"ok", true}};
    // Ignore messages queued for the previous assignment after a slot is replaced.
    const LONG id = type >= 0 ? nextCommandId : 0;
    nextCommandId = nextCommandId == std::numeric_limits<LONG>::max() ? 1 : nextCommandId + 1;
    if (set(index, type, state, reinterpret_cast<WCHAR *>(label.data()), type >= 0 ? receiver : nullptr, id) != 0)
        return failure("Voicemeeter could not change the custom button.");
    currentId = id;
    return {{"ok", true}};
}

void VoicemeeterButtons::disconnect(Set set) {
    for (int i = 0; i < int(commandIds.size()); ++i) {
        if (commandIds[i] && set) {
            WCHAR empty[] = L"";
            set(i, -1, -1, empty, nullptr, 0);
        }
        commandIds[i] = 0;
    }
    if (receiver) DestroyWindow(std::exchange(receiver, nullptr));
    events = {};
    dropped = 0;
}

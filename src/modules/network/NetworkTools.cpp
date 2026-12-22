#include "NetworkTools.h"
#include <QHostInfo>
#include <QNetworkInterface>
#include <cstring>
#include <limits>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QUrl>
#include <QtEndian>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <netlistmgr.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <wrl/client.h>

bool NetworkTools::validTarget(const QString &target) {
    if (target.isEmpty() || target.size() > 253 || target.trimmed() != target) return false;
    QHostAddress address;
    if (address.setAddress(target))
        return !address.isMulticast() && !address.isBroadcast() && address != QHostAddress::AnyIPv4
               && address != QHostAddress::AnyIPv6;
    const auto host = QUrl::toAce(target);
    if (host.isEmpty() || host.size() > 253) return false;
    static const QRegularExpression label(QStringLiteral(R"(^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$)"),
                                          QRegularExpression::CaseInsensitiveOption);
    for (const auto &part : host.split('.'))
        if (!label.match(QString::fromLatin1(part)).hasMatch()) return false;
    return true;
}

QJsonObject NetworkTools::connectivity() {
    QJsonObject state;
    const auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto cleanup = qScopeGuard([hr] { if (SUCCEEDED(hr)) CoUninitialize(); });
    Microsoft::WRL::ComPtr<INetworkListManager> manager;
    NLM_CONNECTIVITY flags{};
    if (SUCCEEDED(CoCreateInstance(CLSID_NetworkListManager, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&manager))) && SUCCEEDED(manager->GetConnectivity(&flags))) {
        const bool ipv4 = flags & NLM_CONNECTIVITY_IPV4_INTERNET;
        const bool ipv6 = flags & NLM_CONNECTIVITY_IPV6_INTERNET;
        const bool local = flags & (NLM_CONNECTIVITY_IPV4_LOCALNETWORK | NLM_CONNECTIVITY_IPV6_LOCALNETWORK |
                                    NLM_CONNECTIVITY_IPV4_SUBNET | NLM_CONNECTIVITY_IPV6_SUBNET);
        state["connected"] = true;
        state["link"] = local || ipv4 || ipv6;
        state["internet"] = ipv4 || ipv6;
        state["ipv4"] = ipv4;
        state["ipv6"] = ipv6;
        state["status"] = ipv4 || ipv6 ? "Internet access" : local ? "Local network only" : "Offline";
        Microsoft::WRL::ComPtr<INetworkCostManager> costs;
        DWORD cost = 0;
        if (SUCCEEDED(manager.As(&costs)) && SUCCEEDED(costs->GetCost(&cost,nullptr)) && cost)
            state["metered"] = bool(cost & (NLM_CONNECTION_COST_FIXED | NLM_CONNECTION_COST_VARIABLE));
    } else {
        state["connected"] = false;
        state["status"] = "Windows could not report connectivity.";
    }
    ULONG bytes = 16384;
    QByteArray storage(int(bytes),Qt::Uninitialized);
    for (int retry = 0; retry < 3; ++retry) {
        auto *first = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(storage.data());
        const auto result = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_GATEWAYS |
            GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST,nullptr,first,&bytes);
        if (result == ERROR_BUFFER_OVERFLOW && bytes < 4 * 1024 * 1024) {
            storage.resize(int(bytes));
            continue;
        }
        if (result != NO_ERROR && result != ERROR_NO_DATA) break;
        int active = 0;
        ULONG best = (std::numeric_limits<ULONG>::max)();
        for (auto *entry = result == NO_ERROR ? first : nullptr; entry; entry = entry->Next) {
            if (entry->IfType == IF_TYPE_SOFTWARE_LOOPBACK || entry->OperStatus != IfOperStatusUp) continue;
            ++active;
            if (!entry->FirstGatewayAddress || entry->Ipv4Metric >= best) continue;
            best = entry->Ipv4Metric;
            auto ip = [](const SOCKET_ADDRESS &addr) {
                return addr.lpSockaddr ? QHostAddress(addr.lpSockaddr).toString() : QString{};
            };
            state["adapter"] = QString::fromWCharArray(entry->FriendlyName).left(240);
            state["gateway"] = ip(entry->FirstGatewayAddress->Address);
            state["dns"] = entry->FirstDnsServerAddress ? QJsonValue(ip(entry->FirstDnsServerAddress->Address)) : QJsonValue::Null;
            state["address"] = QJsonValue::Null;
            for (auto *a = entry->FirstUnicastAddress; a; a = a->Next)
                if (a->Address.lpSockaddr && a->Address.lpSockaddr->sa_family == AF_INET) {
                    state["address"] = ip(a->Address);
                    break;
                }
        }
        state["adapters"] = active;
        break;
    }
    return state;
}

// Only a user-selected, single host. No shell, ports, ranges or discovery.
QJsonObject NetworkTools::check(const QString &target, bool ping) {
    if (!validTarget(target)) return {{"status","Enter a single host name or IP address."}};
    QElapsedTimer timer;
    timer.start();
    QHostAddress address;
    QStringList results;
    QJsonObject state;
    if (!address.setAddress(target)) {
        const auto lookup = QHostInfo::fromName(target);
        state["dns_ms"] = double(timer.elapsed());
        for (const auto &item : lookup.addresses()) {
            if (item.isMulticast() || item.isBroadcast() || item.isNull() ||
                item == QHostAddress::AnyIPv4 || item == QHostAddress::AnyIPv6) continue;
            if (results.size() < 5) results.append(item.toString());
            if (address.isNull() || (address.protocol() != QAbstractSocket::IPv4Protocol &&
                    item.protocol() == QAbstractSocket::IPv4Protocol)) address = item;
        }
        state["resolved"] = !address.isNull();
        if (address.isNull()) {
            state["status"] = "The host name could not be resolved.";
            return state;
        }
    } else results.append(address.toString());
    state["status"] = results.join(", ");
    if (!ping) return state;
    const bool v6 = address.protocol() == QAbstractSocket::IPv6Protocol;
    HANDLE handle = v6 ? Icmp6CreateFile() : IcmpCreateFile();
    if (handle == INVALID_HANDLE_VALUE) {
        state["status"] = "Windows could not start the ping.";
        return state;
    }
    auto close = qScopeGuard([handle] { IcmpCloseHandle(handle); });
    char message[] = "WHAT";
    // Allow for the reply, payload, ICMP error data and IO status block.
    alignas(16) char data[256]{};
    DWORD latency = 0;
    bool success = false;
    if (v6) {
        sockaddr_in6 from{}, to{};
        from.sin6_family = to.sin6_family = AF_INET6;
        const auto ip = address.toIPv6Address();
        std::memcpy(&to.sin6_addr, ip.c, sizeof(ip.c));
        const auto scope = address.scopeId();
        if (!scope.isEmpty()) {
            to.sin6_scope_id = scope.toUInt();
            if (!to.sin6_scope_id)
                to.sin6_scope_id = qMax(0, QNetworkInterface::interfaceIndexFromName(scope));
            if (!to.sin6_scope_id) {
                state["status"] = "Choose a valid IPv6 interface.";
                return state;
            }
        }
        const auto count = Icmp6SendEcho2(handle, nullptr, nullptr, nullptr, &from, &to, message,
                                           sizeof(message), nullptr, data, sizeof(data), 1500);
        const auto *reply = reinterpret_cast<ICMPV6_ECHO_REPLY *>(data);
        success = count && reply->Status == IP_SUCCESS;
        if (success) latency = reply->RoundTripTime;
    } else {
        const auto count = IcmpSendEcho(handle, qToBigEndian(address.toIPv4Address()), message,
                                        sizeof(message), nullptr, data, sizeof(data), 1500);
        const auto *reply = reinterpret_cast<ICMP_ECHO_REPLY *>(data);
        success = count && reply->Status == IP_SUCCESS;
        if (success) latency = reply->RoundTripTime;
    }
    state["reachable"] = success;
    if (success) {
        state["ping_ms"] = double(latency);
        state["status"] = QString("%1 · %2 ms").arg(address.toString()).arg(latency);
    } else state["status"] = "No echo reply. The host may block ping.";
    return state;
}

QJsonArray NetworkTools::readings(const QJsonObject &state, const QJsonObject &probe) {
    QJsonArray rows;
    auto add = [&](QString key, QString name, QString kind, bool isProbe = false, QString unit = {}) {
        auto value = (isProbe ? probe : state).value(key);
        if (value.isUndefined() || (value.isString() && value.toString().isEmpty())) value = QJsonValue::Null;
        rows.append(QJsonObject{{"id","network_"+key},{"name",name},{"kind",kind},{"value",value},
            {"source","network"},{"group",isProbe ? "Host check" : "PC connectivity"},{"type",0},
            {"unit",unit},{"recommended",false},{"available",!value.isNull()},
            {"state_class", kind == "number" ? "measurement" : ""}});
    };
    add("link","Network connected","binary");
    add("internet","Internet access","binary");
    add("ipv4","IPv4 Internet access","binary");
    add("ipv6","IPv6 Internet access","binary");
    add("metered","Metered connection","binary");
    add("adapters","Active adapters","number");
    add("adapter","Adapter","text");
    add("address","Local IPv4 address","text");
    add("gateway","Gateway","text");
    add("dns","DNS server","text");
    add("resolved","Last DNS lookup succeeded","binary",true);
    add("dns_ms","Last DNS lookup time","number",true,"ms");
    add("reachable","Last ping succeeded","binary",true);
    add("ping_ms","Last ping time","number",true,"ms");
    return rows;
}

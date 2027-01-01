#include "notifications.h"

#include "base/dbus.h"

#include <chrono>
#include <map>
#include <vector>

using namespace cutefish::base::dbus;

namespace drop {

namespace {

constexpr const char* kService = "org.freedesktop.Notifications";
constexpr const char* kInterface = "org.freedesktop.Notifications";
constexpr const char* kPath = "/org/freedesktop/Notifications";
constexpr const char* kCutefishService = "org.cutefish.Notification";
constexpr const char* kCutefishInterface = "org.cutefish.Notification";
constexpr const char* kCutefishPath = "/Notification";
constexpr const char* kDesktopEntry = "cutefish-drop.desktop";

bool bannersAllowed(Connection* bus)
{
    if (!bus)
        return false;
    Proxy busProxy(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus");
    auto owner = busProxy.call("NameHasOwner", std::string(kCutefishService));
    if (owner.isError() || !owner.value<bool>(0).value_or(false))
        return true; // Not a Cutefish desktop: the server shows what it is given.

    Proxy cutefish(bus, kCutefishService, kCutefishPath, kCutefishInterface);
    const auto dnd = cutefish.property<bool>("doNotDisturb");
    if (dnd.value_or(false))
        return false;

    auto applications = cutefish.call("applications");
    using AppMap = std::map<std::string, Variant>;
    auto list = applications.value<std::vector<AppMap>>(0);
    if (list) {
        for (const auto& application : *list) {
            auto key = application.find("key");
            if (key == application.end())
                continue;
            auto keyText = key->second.get<std::string>();
            if (!keyText || *keyText != kDesktopEntry)
                continue;
            auto mode = application.find("mode");
            if (mode != application.end()) {
                auto modeValue = mode->second.get<int32_t>();
                if (modeValue && *modeValue != 0)
                    return false; // 0 = banners, 1 = center only, 2 = off.
            }
        }
    }
    return true;
}

} // namespace

struct IncomingNotification::Private
{
    Match actionMatch;
    Match closedMatch;
};

IncomingNotification::IncomingNotification(Connection* bus, uint32_t id,
                                           std::function<void(const std::string&)> onAction,
                                           std::function<void()> onClosed)
    : m_bus(bus)
    , m_id(id)
    , m_onAction(std::move(onAction))
    , m_onClosed(std::move(onClosed))
    , d(std::make_unique<Private>())
{
}

IncomingNotification::~IncomingNotification()
{
    close();
}

std::unique_ptr<IncomingNotification> IncomingNotification::show(
    Connection* bus, const std::string& summary, const std::string& body, const std::string& acceptLabel,
    const std::string& declineLabel, const std::string& iconPath,
    std::function<void(const std::string&)> onAction, std::function<void()> onClosed)
{
    if (!bus || !bannersAllowed(bus))
        return nullptr;

    auto notification = std::unique_ptr<IncomingNotification>(
        new IncomingNotification(bus, 0, std::move(onAction), std::move(onClosed)));

    // Listen before Notify: a fast button press must not fall between the call
    // and the listener. The id is checked once the reply arrives.
    notification->d->actionMatch = bus->subscribe(
        MatchRule{.path = kPath, .interface = kInterface, .member = "ActionInvoked"},
        [self = notification.get()](const Message& message) {
            // Signals arriving before the Notify reply has an id are dropped.
            auto id = message.argument<uint32_t>(0);
            auto action = message.argument<std::string>(1);
            if (id && action)
                self->handleSignal(*id, *action, false);
        });
    notification->d->closedMatch = bus->subscribe(
        MatchRule{.path = kPath, .interface = kInterface, .member = "NotificationClosed"},
        [self = notification.get()](const Message& message) {
            auto id = message.argument<uint32_t>(0);
            if (id)
                self->handleSignal(*id, {}, true);
        });

    auto* connection = bus;
    Message call = connection->newMethodCall(kService, kPath, kInterface, "Notify");
    std::vector<std::string> actions = {"default", "", "accept", acceptLabel, "decline", declineLabel};
    std::map<std::string, Variant> hints = {
        {"desktop-entry", Variant(std::string(kDesktopEntry))},
        {"urgency", Variant(uint8_t(1))},
    };
    call.append(std::string("Drop"), uint32_t(0), iconPath, summary, body, actions, hints, int32_t(0));
    const Reply reply = connection->call(call, std::chrono::seconds(3));
    if (reply.isError()) {
        notification->close();
        return nullptr;
    }
    const auto id = reply.value<uint32_t>(0);
    if (!id || *id == 0) {
        notification->close();
        return nullptr;
    }
    notification->m_id = *id;
    return notification;
}

void IncomingNotification::handleSignal(uint32_t id, const std::string& action, bool closed)
{
    if (m_released || id != m_id)
        return;
    if (closed) {
        if (m_closed)
            return;
        m_closed = true;
        d->actionMatch.reset();
        d->closedMatch.reset();
        if (m_onClosed)
            m_onClosed();
        return;
    }
    if (action == "closed") {
        if (!m_closed) {
            m_closed = true;
            if (m_onClosed)
                m_onClosed();
        }
        return;
    }
    if (m_onAction)
        m_onAction(action);
}

void IncomingNotification::close()
{
    if (m_released) {
        return;
    }
    m_released = true;
    m_closed = true;
    if (m_bus && m_id != 0) {
        Proxy notifications(m_bus, kService, kPath, kInterface);
        notifications.setTimeout(std::chrono::seconds(2));
        (void)notifications.call("CloseNotification", m_id);
    }
    if (d) {
        d->actionMatch.reset();
        d->closedMatch.reset();
    }
}

} // namespace drop

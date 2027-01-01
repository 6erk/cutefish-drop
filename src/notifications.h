// Incoming request banner on the Cutefish desktop notification server.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace cutefish::base::dbus {
class Connection;
}

namespace drop {

// A desktop banner with Accept and Decline buttons. The Cutefish shell reports
// the pressed button back over D-Bus: "default" for the banner itself,
// "accept" and "decline" for the two buttons.
class IncomingNotification
{
public:
    // Returns null when no banner can be shown: no session bus, or Cutefish is
    // set to keep quiet (Do Not Disturb, or this app set to Center Only/Off).
    static std::unique_ptr<IncomingNotification> show(
        cutefish::base::dbus::Connection* bus,
        const std::string& summary,
        const std::string& body,
        const std::string& acceptLabel,
        const std::string& declineLabel,
        const std::string& iconPath,
        std::function<void(const std::string& action)> onAction,
        std::function<void()> onClosed);

    ~IncomingNotification();

    IncomingNotification(const IncomingNotification&) = delete;
    IncomingNotification& operator=(const IncomingNotification&) = delete;

    // Removes the banner from the screen and frees the bus subscriptions.
    void close();
    bool isClosed() const { return m_closed; }

private:
    IncomingNotification(cutefish::base::dbus::Connection* bus, uint32_t id,
                         std::function<void(const std::string&)> onAction, std::function<void()> onClosed);
    void handleSignal(uint32_t id, const std::string& action, bool closed);

    cutefish::base::dbus::Connection* m_bus = nullptr;
    uint32_t m_id = 0;
    std::function<void(const std::string&)> m_onAction;
    std::function<void()> m_onClosed;
    bool m_closed = false;
    bool m_released = false;
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace drop

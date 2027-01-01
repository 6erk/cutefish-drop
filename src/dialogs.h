// Small input dialogs: PIN, manual address, message and chat-style text.
#pragma once

#include <functional>
#include <string>

namespace cutefish::ui {
class Window;
}

namespace drop::dialogs {

using TextDone = std::function<void(bool accepted, const std::string& text)>;

// One line of text. `notice` shows an extra line above the field (errors).
void promptText(cutefish::ui::Window* parent, const std::string& title, const std::string& initial,
                const std::string& placeholder, const std::string& confirmLabel, bool password,
                const std::string& notice, TextDone done);

// Several lines of text, e.g. a message to send.
void promptMultiline(cutefish::ui::Window* parent, const std::string& title, const std::string& confirmLabel,
                     TextDone done);

// A yes/no confirmation dialog. `done` runs only when confirmed.
void confirm(cutefish::ui::Window* parent, const std::string& title, const std::string& message,
             const std::string& confirmLabel, bool destructive, std::function<void()> done);

// A message dialog with a Close button. `fontSize` and `center` shape the body text.
void message(cutefish::ui::Window* parent, const std::string& title, const std::string& body,
             double fontSize = 13, bool center = false);

// A scannable QR code dialog with the link label and optional PIN below it.
void qrCode(cutefish::ui::Window* parent, const std::string& data, const std::string& label,
            const std::string& pin);

} // namespace drop::dialogs

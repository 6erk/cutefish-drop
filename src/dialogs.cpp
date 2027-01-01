#include "dialogs.h"

#include "base/event_loop.h"
#include "i18n.h"
#include "qr.h"
#include "ui/application.h"
#include "ui/dialog_window.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/text_area.h"
#include "ui/text_field.h"
#include "ui/view.h"

#include <memory>

using namespace cutefish::ui;

namespace drop::dialogs {

namespace {

class PromptContent final : public View
{
public:
    PromptContent(bool multiline, const std::string& initial, const std::string& placeholder, bool password,
                  const std::string& notice)
        : m_multiline(multiline)
    {
        if (!notice.empty()) {
            m_notice = addChild<Label>(notice);
            m_notice->setColor(ColorRecipe(Color::rgb(0xFF453A)));
        }
        if (multiline) {
            m_area = addChild<TextArea>(initial);
            m_area->setPlaceholder(placeholder);
            m_area->setWrapMode(TextArea::WrapMode::WordWrap);
        } else {
            m_field = addChild<TextField>(initial);
            m_field->setPlaceholder(placeholder);
            if (password)
                m_field->setEchoMode(TextField::EchoMode::Password);
            m_field->onAccepted = [this] { confirm(); };
        }
        m_cancel = addChild<DialogButton>("", false);
        m_confirm = addChild<DialogButton>("", true);
        m_cancel->onClicked = [this] {
            finish(false);
            if (closeRequest)
                closeRequest();
        };
        m_confirm->onClicked = [this] { confirm(); };
    }

    void setLabels(const std::string& cancelText, const std::string& confirmText)
    {
        m_cancel->setText(cancelText);
        m_confirm->setText(confirmText);
    }

    void setNotice(const std::string& text)
    {
        if (!m_notice) {
            m_notice = addChild<Label>(text);
            m_notice->setColor(ColorRecipe(Color::rgb(0xFF453A)));
            requestLayout();
        } else {
            m_notice->setText(text);
        }
    }

    void requireNonEmpty(const std::string& notice)
    {
        m_requireNonEmpty = true;
        m_emptyNotice = notice;
    }

    void setFocusToField()
    {
        if (m_field)
            m_field->setFocus();
        else if (m_area)
            m_area->setFocus();
    }

    std::string text() const
    {
        if (m_area)
            return m_area->text();
        if (m_field)
            return m_field->text();
        return {};
    }

    void confirm()
    {
        if (finished)
            return;
        const std::string value = text();
        if (m_requireNonEmpty && value.find_first_not_of(" \t\r\n") == std::string::npos) {
            setNotice(m_emptyNotice);
            return;
        }
        finish(true);
        if (closeRequest)
            closeRequest();
    }

    void finish(bool accepted)
    {
        if (finished)
            return;
        finished = true;
        if (done && *done) {
            auto callback = *done;
            *done = nullptr;
            callback(accepted, text());
        }
    }

    std::shared_ptr<TextDone> done;
    std::function<void()> closeRequest;
    bool finished = false;

    SizeF sizeHint() const override { return {360, heightForWidth(360)}; }

    double heightForWidth(double width) const override
    {
        double height = m_notice ? 24 : 0;
        height += m_multiline ? 112 : 38;
        height += 14 + 34;
        return height;
    }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const RectF bounds = localRect();
        double y = 0;
        if (m_notice) {
            m_notice->setGeometry({0, 0, bounds.width, 20});
            y += 24;
        }
        if (m_multiline)
            m_area->setGeometry({0, y, bounds.width, 112});
        else
            m_field->setGeometry({0, y, bounds.width, 38});
        const double buttonWidth = 88;
        const double buttonHeight = 34;
        const double buttonY = bounds.height - buttonHeight;
        m_confirm->setGeometry({bounds.width - buttonWidth, buttonY, buttonWidth, buttonHeight});
        m_cancel->setGeometry({bounds.width - 2 * buttonWidth - 8, buttonY, buttonWidth, buttonHeight});
    }

    void paint(Painter&) override {}

private:
    bool m_multiline = false;
    bool m_requireNonEmpty = false;
    std::string m_emptyNotice;
    Label* m_notice = nullptr;
    TextField* m_field = nullptr;
    TextArea* m_area = nullptr;
    DialogButton* m_cancel = nullptr;
    DialogButton* m_confirm = nullptr;
};

void openPrompt(Window* parent, const std::string& title, double width, std::unique_ptr<PromptContent> content,
                const std::string& cancelText, const std::string& confirmText, TextDone done)
{
    if (!parent)
        return;
    content->setLabels(cancelText, confirmText);
    auto dialog = std::make_shared<DialogWindow>(parent, title, width);
    PromptContent* raw = content.get();
    raw->done = std::make_shared<TextDone>(std::move(done));
    raw->closeRequest = [dialog] { dialog->close(); };
    dialog->setContentView(std::move(content));
    dialog->onClosed = [dialog, raw]() {
        raw->finish(false);
        raw->done.reset();
        raw->closeRequest = nullptr;
        auto handle = Application::instance()->loop().handle();
        handle.post([dialog]() mutable { dialog->onClosed = nullptr; });
    };
    raw->setFocusToField();
    dialog->show();
}

class ConfirmContent final : public View
{
public:
    ConfirmContent(const std::string& message, const std::string& confirmLabel, bool destructive)
    {
        m_message = addChild<Label>(message);
        m_message->setWrap(true);
        m_message->setFontSize(13);
        m_message->setMaximumLineCount(10000);
        m_cancel = addChild<DialogButton>(i18n::tr("general.cancel"), false);
        m_confirm = addChild<DialogButton>(confirmLabel, true);
        m_confirm->setDestructive(destructive);
        m_cancel->onClicked = [this] {
            if (closeRequest)
                closeRequest();
        };
        m_confirm->onClicked = [this] {
            if (done && *done) {
                auto callback = *done;
                *done = nullptr;
                callback();
            }
            if (closeRequest)
                closeRequest();
        };
    }

    std::shared_ptr<std::function<void()>> done;
    std::function<void()> closeRequest;

    SizeF sizeHint() const override { return {360, heightForWidth(360)}; }
    double heightForWidth(double width) const override
    {
        return m_message->heightForWidth(width) + 18 + 34;
    }
    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const RectF bounds = localRect();
        const double textHeight = m_message->heightForWidth(bounds.width);
        m_message->setGeometry({0, 0, bounds.width, textHeight});
        const double buttonWidth = 88;
        const double buttonHeight = 34;
        const double buttonY = bounds.height - buttonHeight;
        m_confirm->setGeometry({bounds.width - buttonWidth, buttonY, buttonWidth, buttonHeight});
        m_cancel->setGeometry({bounds.width - 2 * buttonWidth - 8, buttonY, buttonWidth, buttonHeight});
    }
    void paint(Painter&) override {}

private:
    Label* m_message = nullptr;
    DialogButton* m_cancel = nullptr;
    DialogButton* m_confirm = nullptr;
};

class MessageContent final : public View
{
public:
    MessageContent(const std::string& body, double fontSize, bool center)
    {
        m_body = addChild<Label>(body);
        m_body->setWrap(true);
        m_body->setFontSize(fontSize);
        m_body->setMaximumLineCount(10000);
        m_body->setTextAlignment(center ? Label::TextAlignment::Center : Label::TextAlignment::Left);
        m_close = addChild<DialogButton>(i18n::tr("general.close"), true);
        m_close->onClicked = [this] {
            if (closeRequest)
                closeRequest();
        };
    }
    std::function<void()> closeRequest;

    SizeF sizeHint() const override { return {m_width, heightForWidth(m_width)}; }
    double heightForWidth(double width) const override
    {
        return m_body->heightForWidth(width) + 18 + 34;
    }
    bool acceptsPointer() const override { return true; }
    double m_width = 420;

protected:
    void layout() override
    {
        const RectF bounds = localRect();
        const double textHeight = m_body->heightForWidth(bounds.width);
        m_body->setGeometry({0, 0, bounds.width, textHeight});
        const double buttonWidth = 88;
        const double buttonHeight = 34;
        m_close->setGeometry({bounds.width - buttonWidth, bounds.height - buttonHeight, buttonWidth, buttonHeight});
    }
    void paint(Painter&) override {}

private:
    Label* m_body = nullptr;
    DialogButton* m_close = nullptr;
};

class QrContent final : public View
{
public:
    QrContent(const std::string& data, const std::string& label, const std::string& pin)
    {
        m_matrix = qr::encode(data, m_n);
        m_label = addChild<Label>(label);
        m_label->setWrap(true);
        m_label->setFontSize(13);
        m_label->setTextAlignment(Label::TextAlignment::Center);
        m_label->setMaximumLineCount(10000);
        if (!pin.empty()) {
            m_pin = addChild<Label>("PIN: " + pin);
            m_pin->setFontSize(14);
            m_pin->setWeight(600);
            m_pin->setTextAlignment(Label::TextAlignment::Center);
        }
        m_close = addChild<DialogButton>(i18n::tr("general.close"), true);
        m_close->onClicked = [this] {
            if (closeRequest)
                closeRequest();
        };
    }
    std::function<void()> closeRequest;

    SizeF sizeHint() const override { return {280, heightForWidth(280)}; }
    double heightForWidth(double width) const override
    {
        double height = 200 + 14 + m_label->heightForWidth(width);
        if (m_pin)
            height += 6 + 22;
        return height + 18 + 34;
    }
    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const RectF bounds = localRect();
        const double qrX = (bounds.width - 200) / 2;
        m_qr = {qrX, 0, 200, 200};
        double y = 214;
        const double labelHeight = m_label->heightForWidth(bounds.width);
        m_label->setGeometry({0, y, bounds.width, labelHeight});
        y += labelHeight;
        if (m_pin) {
            y += 6;
            m_pin->setGeometry({0, y, bounds.width, 22});
        }
        const double buttonWidth = 88;
        const double buttonHeight = 34;
        m_close->setGeometry({bounds.width - buttonWidth, bounds.height - buttonHeight, buttonWidth, buttonHeight});
    }
    void paint(Painter& painter) override
    {
        painter.fillRoundedRect(m_qr, 12, Color::rgb(0xFFFFFF));
        if (m_matrix.empty() || m_n <= 0)
            return;
        const double module = 200.0 / double(m_n + 8);
        const double originX = m_qr.x + 4 * module;
        const double originY = m_qr.y + 4 * module;
        const Color dark = Color::rgb(0x111111);
        for (int y = 0; y < m_n; ++y) {
            for (int x = 0; x < m_n; ++x) {
                if (!m_matrix[std::size_t(y * m_n + x)])
                    continue;
                painter.fillRect({originX + x * module, originY + y * module, module + 0.4, module + 0.4}, dark);
            }
        }
    }

private:
    std::vector<uint8_t> m_matrix;
    int m_n = 0;
    RectF m_qr;
    Label* m_label = nullptr;
    Label* m_pin = nullptr;
    DialogButton* m_close = nullptr;
};

} // namespace

void promptText(Window* parent, const std::string& title, const std::string& initial,
                const std::string& placeholder, const std::string& confirmLabel, bool password,
                const std::string& notice, TextDone done)
{
    auto content = std::make_unique<PromptContent>(false, initial, placeholder, password, notice);
    openPrompt(parent, title, 380, std::move(content), i18n::tr("general.cancel"), confirmLabel, std::move(done));
}

void promptMultiline(Window* parent, const std::string& title, const std::string& confirmLabel, TextDone done)
{
    auto content = std::make_unique<PromptContent>(true, std::string(), std::string(), false, std::string());
    content->requireNonEmpty(i18n::tr("sendTab.placeItems"));
    openPrompt(parent, title, 420, std::move(content), i18n::tr("general.cancel"), confirmLabel, std::move(done));
}

void confirm(Window* parent, const std::string& title, const std::string& message,
             const std::string& confirmLabel, bool destructive, std::function<void()> done)
{
    if (!parent)
        return;
    auto dialog = std::make_shared<DialogWindow>(parent, title, 400);
    auto content = std::make_unique<ConfirmContent>(message, confirmLabel, destructive);
    ConfirmContent* raw = content.get();
    raw->done = std::make_shared<std::function<void()>>(std::move(done));
    raw->closeRequest = [dialog] { dialog->close(); };
    dialog->setContentView(std::move(content));
    dialog->onClosed = [dialog, raw]() {
        raw->done.reset();
        raw->closeRequest = nullptr;
        auto handle = Application::instance()->loop().handle();
        handle.post([dialog]() mutable { dialog->onClosed = nullptr; });
    };
    dialog->show();
}

void message(Window* parent, const std::string& title, const std::string& body, double fontSize, bool center)
{
    if (!parent)
        return;
    auto dialog = std::make_shared<DialogWindow>(parent, title, 440);
    auto content = std::make_unique<MessageContent>(body, fontSize, center);
    MessageContent* raw = content.get();
    raw->closeRequest = [dialog] { dialog->close(); };
    dialog->setContentView(std::move(content));
    dialog->onClosed = [dialog, raw]() {
        raw->closeRequest = nullptr;
        auto handle = Application::instance()->loop().handle();
        handle.post([dialog]() mutable { dialog->onClosed = nullptr; });
    };
    dialog->show();
}

void qrCode(Window* parent, const std::string& data, const std::string& label, const std::string& pin)
{
    if (!parent)
        return;
    auto dialog = std::make_shared<DialogWindow>(parent, i18n::tr("dialogs.qr.title"), 328);
    auto content = std::make_unique<QrContent>(data, label, pin);
    QrContent* raw = content.get();
    raw->closeRequest = [dialog] { dialog->close(); };
    dialog->setContentView(std::move(content));
    dialog->onClosed = [dialog, raw]() {
        raw->closeRequest = nullptr;
        auto handle = Application::instance()->loop().handle();
        handle.post([dialog]() mutable { dialog->onClosed = nullptr; });
    };
    dialog->show();
}

} // namespace drop::dialogs

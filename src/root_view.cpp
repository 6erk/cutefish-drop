#include "root_view.h"

#include "base/locale.h"
#include "i18n.h"
#include "theme.h"
#include "ui/icon.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/menu.h"
#include "ui/text_field.h"
#include "ui/window.h"
#include "ui/window_controls.h"
#include "ui/window_header.h"

#include <algorithm>
#include <cmath>
#include <functional>

using namespace cutefish::ui;

namespace drop {

namespace {

const Color kTransparent{0, 0, 0, 0};

constexpr int kRegular = 400;
constexpr int kMedium = 500;
constexpr int kSemiBold = 600;
constexpr int kBold = 700;

Label::TextAlignment alignmentOf(int value)
{
    if (value == 1)
        return Label::TextAlignment::Center;
    if (value == 2)
        return Label::TextAlignment::Right;
    return Label::TextAlignment::Left;
}

double codePointWidth(uint32_t cp, double size)
{
    if (cp == '\t')
        return size * 2.0;
    if (cp < 0x80)
        return size * 0.56;
    if (cp >= 0x2E80)
        return size * 1.0;
    return size * 0.62;
}

double approxTextWidth(const std::string& text, double size)
{
    double width = 0;
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        uint32_t cp = c;
        size_t length = 1;
        if (c >= 0xF0) {
            length = 4;
            cp = c & 0x07;
        } else if (c >= 0xE0) {
            length = 3;
            cp = c & 0x0F;
        } else if (c >= 0xC0) {
            length = 2;
            cp = c & 0x1F;
        }
        for (size_t k = 1; k < length && i + k < text.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        width += codePointWidth(cp, size);
        i += length;
    }
    return width;
}

double wrappedHeight(const std::string& text, double width, double size)
{
    if (width <= 0)
        return size * 1.4;
    int lines = 1;
    double lineWidth = 0;
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        uint32_t cp = c;
        size_t length = 1;
        if (c >= 0xF0) {
            length = 4;
            cp = c & 0x07;
        } else if (c >= 0xE0) {
            length = 3;
            cp = c & 0x0F;
        } else if (c >= 0xC0) {
            length = 2;
            cp = c & 0x1F;
        }
        for (size_t k = 1; k < length && i + k < text.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        i += length;
        if (cp == '\n') {
            ++lines;
            lineWidth = 0;
            continue;
        }
        const double w = codePointWidth(cp, size);
        if (lineWidth + w > width && lineWidth > 0) {
            ++lines;
            lineWidth = w;
        } else {
            lineWidth += w;
        }
    }
    return lines * size * 1.42;
}

Color mix(Color a, Color b, double t)
{
    const double clamped = std::clamp(t, 0.0, 1.0);
    return Color{uint8_t(a.r + (b.r - a.r) * clamped), uint8_t(a.g + (b.g - a.g) * clamped),
                 uint8_t(a.b + (b.b - a.b) * clamped), uint8_t(a.a + (b.a - a.a) * clamped)};
}

Color hoverColor(Color base)
{
    const Palette p = palette();
    return mix(base, Theme::current().darkMode ? Color::rgb(0xFFFFFF) : Color::rgb(0x000000), 0.08);
}

std::string hostForUrl(const std::string& address)
{
    return address.find(':') != std::string::npos ? "[" + address + "]" : address;
}

std::string baseName(const std::string& path)
{
    if (path.empty())
        return {};
    std::string trimmed = path;
    while (trimmed.size() > 1 && trimmed.back() == '/')
        trimmed.pop_back();
    const size_t slash = trimmed.find_last_of('/');
    return slash == std::string::npos ? trimmed : trimmed.substr(slash + 1);
}

} // namespace

RootView::RootView(DropApp* app)
    : app_(app)
{
    for (int i = 0; i < 320; ++i) {
        Label* label = addChild<Label>();
        label->setVisible(false);
        labelPool_.push_back(label);
    }
    for (int i = 0; i < 84; ++i) {
        Icon* icon = addChild<Icon>();
        icon->setVisible(false);
        iconPool_.push_back(icon);
    }

    auto makeField = [this]() {
        TextField* field = addChild<TextField>();
        field->setFontSize(13);
        field->setVisible(false);
        field->setFrameVisible(false);
        field->setHorizontallyCentered(true);
        return field;
    };
    app_->aliasField = makeField();
    app_->portField = makeField();
    app_->pinField = makeField();
    app_->modelField = makeField();
    app_->timeoutField = makeField();
    app_->multicastField = makeField();

    measureLabel_ = addChild<Label>();
    measureLabel_->setVisible(false);
    header_ = addChild<WindowHeader>(metrics::headerHeight);
    header_->setButtonMargin(8);
}

RootView::~RootView() = default;

void RootView::refreshAll()
{
    requestLayout();
    requestPaint();
}

void RootView::refreshPaintOnly()
{
    requestPaint();
}

void RootView::setSpinAngles(double receiveDeg, double scanDeg, double spinnerDeg)
{
    if (receiveDeg == receiveDeg_ && scanDeg == scanDeg_ && spinnerDeg == spinnerDeg_)
        return;
    receiveDeg_ = receiveDeg;
    scanDeg_ = scanDeg;
    spinnerDeg_ = spinnerDeg;
    requestPaint();
}

void RootView::stopScrolling()
{
    if (scroller_)
        scroller_->cancel(false);
}

void RootView::resetInfoPanel()
{
    showAdvanced_ = false;
}

Scroller::Axis RootView::horizontalAxis() const
{
    return {};
}

Scroller::Axis RootView::verticalAxis() const
{
    Scroller::Axis axis;
    axis.minimum = 0;
    axis.maximum = std::max(0.0, maxScroll_);
    axis.viewport = std::max(1.0, viewBottom());
    axis.enabled = maxScroll_ > 0.5;
    return axis;
}

PointF RootView::position() const
{
    return {0, app_ ? app_->scroll_ : 0.0};
}

void RootView::applyPosition(PointF position)
{
    if (!app_)
        return;
    app_->scroll_ = std::clamp(position.y, 0.0, std::max(0.0, maxScroll_));
    refreshAll();
}

void RootView::syncSettingsFields()
{
    if (!app_)
        return;
    if (app_->aliasField)
        app_->aliasField->setText(app_->settings_.alias);
    if (app_->portField)
        app_->portField->setText(std::to_string(app_->settings_.port));
    if (app_->pinField)
        app_->pinField->setText(app_->settings_.receivePin);
    if (app_->modelField)
        app_->modelField->setText(app_->settings_.deviceModel);
    if (app_->timeoutField)
        app_->timeoutField->setText(std::to_string(app_->settings_.discoveryTimeout));
    if (app_->multicastField)
        app_->multicastField->setText(app_->settings_.multicastGroup);
}

// ---------------------------------------------------------------------------
// Builders for the draw list and child pools
// ---------------------------------------------------------------------------

void RootView::fillRect(const RectF& rect, Color color)
{
    if (color.a == 0)
        return;
    ops_.push_back({Shape::Rect, rect, 0, color, {}, 0, 0});
}

void RootView::rounded(const RectF& rect, double radius, Color fill, Color border, double borderWidth)
{
    if (fill.a == 0 && (border.a == 0 || borderWidth <= 0))
        return;
    ops_.push_back({Shape::Rounded, rect, radius, fill, border, borderWidth, 0});
}

void RootView::ellipse(const RectF& rect, Color color)
{
    if (color.a == 0)
        return;
    ops_.push_back({Shape::Ellipse, rect, 0, color, {}, 0, 0});
}

void RootView::line(PointF from, PointF to, Color color, double width)
{
    ops_.push_back({Shape::Line, {from.x, from.y, to.x, to.y}, 0, color, {}, width, 0});
}

void RootView::progressBar(const RectF& rect, double value, Color track, Color fill)
{
    ops_.push_back({Shape::Progress, rect, rect.height / 2, track, fill, 0, std::clamp(value, 0.0, 1.0)});
}

void RootView::orbitMark(const RectF& rect, Color color)
{
    ops_.push_back({Shape::OrbitMark, rect, 0, color, {}, 0, 0});
}

void RootView::spinOrbitMark(const RectF& rect, Color color)
{
    ops_.push_back({Shape::SpinOrbit, rect, 0, color, {}, 0, 0});
}

void RootView::spinner(const RectF& rect, Color color)
{
    ops_.push_back({Shape::Spinner, rect, 0, color, {}, 0, 0});
}

void RootView::spinRefresh(const RectF& rect, Color color)
{
    ops_.push_back({Shape::SpinRefresh, rect, 0, color, {}, 0, 0});
}

void RootView::checkbox(const RectF& box, bool checked)
{
    const Palette p = palette();
    if (checked) {
        rounded(box, 4, p.accent);
        putIcon({box.x + 2.5, box.y + 2.5, box.width - 5, box.height - 5}, "check", Color::rgb(0xFFFFFF));
    } else {
        rounded(box, 4, kTransparent, p.text.withAlpha(0.42), 1.6);
    }
}

void RootView::switchControl(const RectF& track, bool on)
{
    const Palette p = palette();
    const Color off = p.text.withAlpha(Theme::current().darkMode ? 0.30 : 0.20);
    rounded(track, track.height / 2, on ? p.accent : off);
    const double knob = track.height - 6;
    ellipse({on ? track.x + track.width - knob - 3 : track.x + 3, track.y + 3, knob, knob}, Color::rgb(0xFFFFFF));
}

void RootView::putLabel(const RectF& rect, const std::string& text, double fontSize, int weight, Color color,
                        int align, bool wrap, bool elide, bool vcenter, int maxLines)
{
    if (text.empty())
        return;
    // Header stays fixed; labels scrolled under it must not draw over it.
    if (clipTop_ > 0 && rect.y < clipTop_ - 0.5)
        return;
    if (labelCursor_ >= labelPool_.size()) {
        Label* extra = addChild<Label>();
        labelPool_.push_back(extra);
        // Keep the header on top of the new label.
        if (header_)
            raiseChild(header_);
    }
    Label* label = labelPool_[labelCursor_++];
    label->setVisible(true);
    label->setGeometry(rect);
    label->setText(text);
    label->setFontSize(fontSize);
    label->setWeight(weight);
    label->setColor(ColorRecipe(color));
    label->setWrap(wrap);
    label->setElide(elide ? (wrap ? Label::Elide::None : Label::Elide::Right) : Label::Elide::None);
    label->setMaximumLineCount(maxLines > 0 ? maxLines : 10000);
    label->setTextAlignment(alignmentOf(align));
    label->setVerticallyCentered(vcenter);
}

void RootView::putIcon(const RectF& rect, const std::string& glyph, Color color)
{
    if (glyph.empty())
        return;
    if (clipTop_ > 0 && rect.y < clipTop_ - 0.5)
        return;
    if (iconCursor_ >= iconPool_.size()) {
        Icon* extra = addChild<Icon>();
        iconPool_.push_back(extra);
        if (header_)
            raiseChild(header_);
    }
    Icon* icon = iconPool_[iconCursor_++];
    icon->setVisible(true);
    icon->setGeometry(rect);
    icon->setIconName(glyph);
    icon->setSize(std::min(rect.width, rect.height));
    icon->setColor(ColorRecipe(color));
}

double RootView::textWidth(const std::string& text, double fontSize, int weight)
{
    if (measureLabel_) {
        measureLabel_->setFontSize(fontSize);
        measureLabel_->setWeight(weight);
        measureLabel_->setText(text);
        const double width = measureLabel_->sizeHint().width;
        if (width > 0)
            return width;
    }
    return approxTextWidth(text, fontSize);
}

void RootView::addHit(const std::string& id, const RectF& rect, int index)
{
    hits_.push_back({id, rect, index});
}

bool RootView::hovered(const std::string& id, int index) const
{
    return hoverId_ == id && hoverIndex_ == index;
}

bool RootView::pressed(const std::string& id, int index) const
{
    return pressId_ == id && pressIndex_ == index;
}

RectF RootView::mainArea() const
{
    const RectF bounds = localRect();
    return {metrics::sidebarWidth, 0, std::max(0.0, bounds.width - metrics::sidebarWidth), bounds.height};
}

double RootView::columnLeft() const
{
    const RectF area = mainArea();
    const double width = std::min(area.width - 2 * metrics::pagePadding, metrics::contentMaxWidth);
    return area.x + (area.width - width) / 2;
}

double RootView::columnWidth() const
{
    const RectF area = mainArea();
    return std::min(area.width - 2 * metrics::pagePadding, metrics::contentMaxWidth);
}

double RootView::viewBottom() const
{
    return std::max(viewTop() + 100, localRect().height - 22);
}

bool RootView::isPushedPage() const
{
    return app_->overlay_ == Overlay::WebShare || app_->overlay_ == Overlay::WebReceive
        || app_->overlay_ == Overlay::History;
}

double RootView::pushedLeft() const
{
    const double width = localRect().width;
    return std::max(10.0, (width - 600.0) / 2.0 + 10.0);
}

double RootView::pushedWidth() const
{
    return std::min(580.0, std::max(100.0, localRect().width - 2 * pushedLeft()));
}

void RootView::drawScrollbar(const Palette& p, double top, double bottom)
{
    if (maxScroll_ <= 0.5 || bottom - top < 40)
        return;
    const double track = bottom - top;
    const double viewport = std::max(1.0, viewBottom() - top);
    const double total = viewport + maxScroll_;
    const double thumbH = std::clamp(track * viewport / total, 32.0, track);
    const double thumbY = top + (track - thumbH) * std::clamp(app_->scroll_ / maxScroll_, 0.0, 1.0);
    const double w = localRect().width;
    rounded({w - 8, thumbY, 6, thumbH}, 3, p.text.withAlpha(Theme::current().darkMode ? 0.32 : 0.24));
}

void RootView::drawPushedHeader(const Palette& p, const std::string& title)
{
    const double w = localRect().width;
    fillRect({0, 0, w, 48}, p.windowBg);
    if (hovered("pushed:back"))
        rounded({10, 7, 34, 34}, 17, p.rowHover);
    putIcon({18, 15, 19, 19}, "drop-back", p.text);
    addHit("pushed:back", {0, 0, 56, 48});
    putLabel({56, 0, std::max(0.0, w - 112), 48}, title, 14, kBold, p.text, 1);
}

// ---------------------------------------------------------------------------
// Layout: rebuild the whole window content from app state
// ---------------------------------------------------------------------------

void RootView::layout()
{
    rebuild();
}

void RootView::rebuild()
{
    const RectF bounds = localRect();
    if (bounds.width <= 0 || bounds.height <= 0)
        return;

    const bool pushed = isPushedPage();
    for (int pass = 0; pass < 2; ++pass) {
        ops_.clear();
        hits_.clear();
        devicesCache_.clear();
        webUrlsCache_.clear();
        historyCache_.clear();
        historyMenuRects_.clear();
        labelCursor_ = 0;
        iconCursor_ = 0;
        contentHeight_ = 0;
        clipTop_ = 0;

        const Palette p = palette();

        if (header_) {
            // Only the controls take pointer input; the rest of the title bar is
            // handled by RootView so the page tools stay clickable.
            const double controlsW = 8 + 3 * window_controls::kButton + 2 * window_controls::kSpacing + 8;
            header_->setGeometry({0, 0, std::min(controlsW, bounds.width), metrics::headerHeight});
            header_->setVisible(!pushed);
        }
        if (app_->aliasField)
            app_->aliasField->setVisible(false);
        if (app_->portField)
            app_->portField->setVisible(false);
        if (app_->pinField)
            app_->pinField->setVisible(false);
        if (app_->modelField)
            app_->modelField->setVisible(false);
        if (app_->timeoutField)
            app_->timeoutField->setVisible(false);
        if (app_->multicastField)
            app_->multicastField->setVisible(false);

        fillRect(bounds, p.windowBg);
        if (pushed) {
            viewTop_ = 48;
            if (app_->overlay_ == Overlay::History)
                buildHistory();
            else
                buildWebPage();
        } else {
            buildSidebar();
            if (app_->overlay_ == Overlay::None) {
                if (app_->page_ == Page::Receive)
                    buildReceivePage();
                else if (app_->page_ == Page::Send)
                    buildSendPage();
                else
                    buildSettingsPage();
            } else {
                fillRect(mainArea(), p.windowBg);
                switch (app_->overlay_) {
                case Overlay::ReceiveRequest:
                    buildReceiveRequest();
                    break;
                case Overlay::ReceiveProgress:
                    buildReceiveProgress();
                    break;
                case Overlay::SendProgress:
                    buildSendProgress();
                    break;
                case Overlay::None:
                    break;
                default:
                    break;
                }
            }
        }

        if (app_->dropActive_ && app_->canAcceptDrop()) {
            clipTop_ = 0;
            const RectF area = mainArea();
            rounded({area.x + 14, 52, area.width - 28, area.height - 66}, 16, p.accent.withAlpha(0.12), p.accent, 2);
            const RectF labelRect{area.x + 14, 52, area.width - 28, area.height - 66};
            putLabel(labelRect, i18n::tr("sendTab.placeItems"), 17, kSemiBold, p.accent, 1);
        }

        if (pushed) {
            // The header spans the full window and covers scrolled content.
            clipTop_ = 0;
            const std::string title = app_->overlay_ == Overlay::WebShare ? i18n::tr("webSharePage.title")
                : app_->overlay_ == Overlay::WebReceive                     ? i18n::tr("webReceivePage.title")
                                                                             : i18n::tr("receiveHistoryPage.title");
            drawPushedHeader(p, title);
            drawScrollbar(p, 52, bounds.height - 12);
        } else if (app_->scroll_ > 0.5) {
            fillRect({mainLeft(), 0, mainArea().width, viewTop()}, p.windowBg);
            // The Receive tools sit in the header, above the mask.
            if (app_->overlay_ == Overlay::None && app_->page_ == Page::Receive)
                buildReceiveTools(p, false);
        }
        if (!pushed)
            drawScrollbar(p, viewTop(), bounds.height - 20);

        const double nextMax = std::max(0.0, contentHeight_ - viewBottom());
        if (app_->scroll_ <= nextMax + 0.5) {
            maxScroll_ = nextMax;
            app_->maxScroll_ = nextMax;
            break;
        }
        app_->scroll_ = nextMax;
        app_->maxScroll_ = nextMax;
        maxScroll_ = nextMax;
    }

    for (std::size_t i = labelCursor_; i < labelPool_.size(); ++i)
        labelPool_[i]->setVisible(false);
    for (std::size_t i = iconCursor_; i < iconPool_.size(); ++i)
        iconPool_[i]->setVisible(false);
}

void RootView::buildHeader(const std::string& title, const std::string& subtitle)
{
    clipTop_ = 0;
    const Palette p = palette();
    const double x = mainLeft() + metrics::pagePadding;
    const double w = std::max(0.0, mainArea().width - 2 * metrics::pagePadding);
    putLabel({x, 18, w - 130, 26}, title, 22, kBold, p.text);
    double block = 26;
    if (!subtitle.empty()) {
        putLabel({x, 46, w - 130, 16}, subtitle, 12.5, kRegular, p.disabledText);
        block += 18;
    }
    // Header padding, then the 8 px above the scrolling list.
    viewTop_ = 18 + block + 12 + 8;
}

void RootView::buildSidebar()
{
    const Palette p = palette();
    const RectF bounds = localRect();
    const double sidebar = std::min(metrics::sidebarWidth, bounds.width);
    const double pad = 12;
    const double gap = 8;
    const double tileW = std::max(0.0, (sidebar - 2 * pad - gap) / 2);
    const double tileH = metrics::sidebarTileHeight;
    const Color white = Color::rgb(0xFFFFFF);

    fillRect({0, 0, sidebar, bounds.height}, p.sidebar);
    fillRect({sidebar - 1, 0, 1, bounds.height}, p.separator);

    auto tile = [&](int column, const std::string& id, const std::string& glyph, const std::string& text, bool active) {
        const RectF rect{pad + column * (tileW + gap), 46, tileW, tileH};
        const Color fill = active ? (hovered(id) ? hoverColor(p.accent) : p.accent)
                                  : (hovered(id) ? p.tileHover : p.tile);
        rounded(rect, metrics::tileRadius, fill);
        const RectF badge{rect.x + 8, rect.y + 8, 24, 24};
        ellipse(badge, active ? white : p.accent);
        putIcon({badge.x + 4.5, badge.y + 4.5, 15, 15}, glyph, active ? p.accent : white);
        putLabel({rect.x + 8, rect.y + tileH - 24, tileW - 16, 16}, text, 12.5, kSemiBold,
                 active ? white : p.text);
        addHit(id, rect);
    };
    tile(0, "nav:receive", "drop-wifi", i18n::tr("receiveTab.title"), app_->page_ == Page::Receive);
    tile(1, "nav:send", "drop-plane", i18n::tr("sendTab.title"), app_->page_ == Page::Send);

    // Settings sits under the tiles as a quiet row.
    double y = 46 + tileH + 14;
    {
        const bool active = app_->page_ == Page::Settings && app_->overlay_ == Overlay::None;
        const RectF rect{pad, y, sidebar - 2 * pad, 32};
        if (active)
            rounded(rect, 10, p.text.withAlpha(0.10));
        else if (hovered("nav:settings"))
            rounded(rect, 10, p.rowHover);
        putIcon({rect.x + 8, rect.y + 8, 16, 16}, "drop-settings", p.text.withAlpha(0.8));
        putLabel({rect.x + 33, rect.y, rect.width - 41, rect.height}, i18n::tr("settingsTab.title"), 13, kRegular,
                 p.text);
        addHit("nav:settings", rect);
    }

    // The alias and whether other devices can see this one, under the places.
    y += 32 + 2 + 16;
    {
        const RectF dot{pad + 8, y + 4.5, 7, 7};
        ellipse(dot, app_->serverRunning_ ? p.green : p.disabledText.withAlpha(0.6));
        const std::string alias = app_->settings_.alias.empty() ? std::string("Drop") : app_->settings_.alias;
        putLabel({dot.right() + 8, y, sidebar - 20 - (dot.right() + 8), 16}, alias, 12, kRegular, p.disabledText);
    }
}

void RootView::buildReceiveTools(const Palette& p, bool content)
{
    const double buttonSize = 30;
    const double by = 25;
    const double rightEdge = mainLeft() + mainArea().width - metrics::pagePadding;
    const double infoX = rightEdge - buttonSize;
    const double historyX = infoX - 6 - buttonSize;
    auto button = [&](double bx, const std::string& id, const std::string& glyph) {
        const RectF rect{bx, by, buttonSize, buttonSize};
        const Color bg = hovered(id) ? p.text.withAlpha(0.11) : p.text.withAlpha(0.0756);
        rounded(rect, 9, bg);
        if (content) {
            putIcon({bx + 6, by + 6, 18, 18}, glyph, p.text);
            addHit(id, rect);
        }
    };
    if (!showAdvanced_)
        button(historyX, "recv:history", "drop-history");
    button(infoX, "recv:info", "info");
}

void RootView::buildReceivePage()
{
    const Palette p = palette();
    const double x = columnLeft();
    const double w = columnWidth();
    const std::string ips = app_->serverRunning_ && !app_->localIps_.empty() ? app_->localIps_
                                                                           : i18n::tr("general.offline");
    const std::string alias = app_->serverRunning_ && !app_->runningAlias_.empty() ? app_->runningAlias_
        : app_->settings_.alias.empty()                                            ? std::string("Drop")
                                                                                   : app_->settings_.alias;

    buildHeader(i18n::tr("receiveTab.title"), ips);
    buildReceiveTools(p, true);
    clipTop_ = app_->scroll_ > 0.5 ? viewTop() : 0;

    double y = viewTop() - app_->scroll_;

    // Identity card.
    const RectF card{x, y, w, 100};
    rounded(card, metrics::cardRadius, p.card);
    const RectF logoTile{card.x + 18, card.y + 18, 64, 64};
    rounded(logoTile, 18, p.alternate);
    spinOrbitMark({logoTile.x + 13, logoTile.y + 13, 38, 38}, p.accent);
    putLabel({card.x + 98, card.y + 25, card.width - 116, 26}, alias, 21, kBold, p.text);
    ellipse({card.x + 98, card.y + 62.5, 7, 7}, app_->serverRunning_ ? p.green : p.disabledText.withAlpha(0.6));
    putLabel({card.x + 112, card.y + 56, card.width - 130, 20}, ips, 13.5, kRegular, p.disabledText);
    y += card.height + 12;

    // "Receive via link" outlined button.
    {
        const std::string label = i18n::tr("receiveTab.link");
        const double labelW = textWidth(label, 13, kMedium);
        const double pillH = 34;
        const RectF pill{x, y, 16 + 17 + 8 + labelW + 16, pillH};
        const bool hov = hovered("recv:link");
        const Color border = p.text.withAlpha(Theme::current().darkMode ? 0.24 : 0.16);
        rounded(pill, 10, hov ? p.text.withAlpha(0.06) : kTransparent, border, 1);
        putIcon({pill.x + 16, pill.y + (pillH - 17) / 2, 17, 17}, "drop-globe", p.text);
        putLabel({pill.x + 41, pill.y, labelW + 2, pillH}, label, 13, kMedium, p.text);
        addHit("recv:link", pill);
        y += pillH;
    }

    if (showAdvanced_) {
        y += 12;
        const std::vector<std::string> addresses = localAddresses();
        std::string ipText;
        for (const std::string& address : addresses) {
            if (!ipText.empty())
                ipText += ", ";
            ipText += address;
        }
        if (ipText.empty())
            ipText = "-";
        const std::vector<std::pair<std::string, std::string>> rows = {
            {i18n::tr("receiveTab.infoBox.alias"), alias},
            {i18n::tr("receiveTab.infoBox.ip"), ipText},
            {i18n::tr("receiveTab.infoBox.port"), std::to_string(app_->serverRunning_ ? app_->serverPort_ : app_->settings_.port)},
        };
        const double rowH = 34;
        const RectF infoCard{x, y, w, 16 + rowH * double(rows.size())};
        rounded(infoCard, metrics::cardRadius, p.card);
        double ry = infoCard.y + 10;
        for (const auto& [name, value] : rows) {
            putLabel({infoCard.x + 18, ry, 150, rowH - 4}, name, 12.5, kMedium, p.secondaryText);
            putLabel({infoCard.x + 170, ry, infoCard.width - 188, rowH - 4}, value, 12.5, kRegular, p.text, 2);
            ry += rowH;
        }
        y += infoCard.height;
    }

    // Hint text under the button.
    y += 18;
    {
        const std::string help = i18n::tr("sendTab.help");
        const double textH = wrappedHeight(help, w, 12.5);
        putLabel({x, y, w, textH + 4}, help, 12.5, kRegular, p.disabledText, 1, true, false, false, 3);
        y += textH;
    }

    contentHeight_ = y + 24 + app_->scroll_;
}

void RootView::buildSendPage()
{
    const Palette p = palette();
    const double x = columnLeft();
    const double w = columnWidth();
    buildHeader(i18n::tr("sendTab.title"), {});
    clipTop_ = app_->scroll_ > 0.5 ? viewTop() : 0;
    double y = viewTop() - app_->scroll_;

    // Selection card or drop placeholder.
    if (app_->selection_.empty()) {
        const RectF area{x, y, w, 118};
        rounded(area, metrics::cardRadius, hovered("send:pick") ? hoverColor(p.card) : p.card, p.separator, 1);
        putIcon({x + w / 2 - 14, y + 26, 28, 28}, "drop-add", p.secondaryText);
        putLabel({x, y + 64, w, 24}, i18n::tr("sendTab.placeItems"), 14, kMedium, p.secondaryText, 1);
        addHit("send:pick", area);
        y += area.height + 12;
    } else {
        // Header row with counts and "Clear all".
        const int count = int(app_->selection_.size());
        const std::string filesText = i18n::format(i18n::tr("sendTab.selection.files"), {{"files", std::to_string(count)}});
        const std::string sizeText = i18n::format(i18n::tr("sendTab.selection.size"), {{"size", app_->selectionSummarySize()}});
        putLabel({x + 4, y, 180, 34}, filesText, 13, kSemiBold, p.secondaryText);
        putLabel({x + 180, y, 180, 34}, sizeText, 13, kRegular, p.secondaryText);
        if (!(app_->overlay_ == Overlay::WebShare)) {
            const RectF clearRect{x + w - 120, y, 120, 34};
            rounded(clearRect, 8, hovered("send:clear") ? p.tile : kTransparent);
            putLabel({clearRect.x, clearRect.y, clearRect.width - 6, clearRect.height}, i18n::tr("selectedFilesPage.deleteAll"),
                     12.5, kMedium, p.accent, 2);
            addHit("send:clear", clearRect);
        }
        y += 38;

        const RectF listCard{x, y, w, 8 + 50.0 * count};
        rounded(listCard, metrics::cardRadius, p.card);
        double ry = y + 4;
        for (int i = 0; i < count; ++i) {
            const SelectedFile& file = app_->selection_[std::size_t(i)];
            const RectF row{x + 4, ry, w - 8, 50};
            if (hovered("send:row", i))
                rounded(row, 9, p.rowHover);
            const RectF iconTile{row.x + 8, row.y + 9, 32, 32};
            rounded(iconTile, 9, p.tile);
            putIcon({iconTile.x + 7, iconTile.y + 7, 18, 18},
                    file.isMessage ? std::string("drop-message") : fileTypeGlyph(file.fileType),
                    file.isMessage ? p.accent : p.secondaryText);
            std::string title = file.isMessage ? file.messageText : file.name;
            std::replace(title.begin(), title.end(), '\n', ' ');
            putLabel({row.x + 50, row.y + 6, row.width - 50 - 44, 20}, title, 13.5, kRegular, p.text);
            const std::string sub = file.isMessage
                ? i18n::tr("sendTab.picker.text")
                : i18n::format(i18n::tr("sendTab.selection.size"), {{"size", formatSize(file.size)}});
            putLabel({row.x + 50, row.y + 26, row.width - 50 - 44, 16}, sub, 11.5, kRegular, p.disabledText);
            const RectF removeRect{row.x + row.width - 38, row.y + 11, 28, 28};
            rounded(removeRect, 14, hovered("send:remove", i) ? p.tileHover : kTransparent);
            putIcon({removeRect.x + 7, removeRect.y + 7, 14, 14}, "clear", p.secondaryText);
            addHit("send:remove", removeRect, i);
            addHit("send:row", row, i);
            ry += 50;
        }
        y += listCard.height + 12;
    }

    // Picker buttons: File, Folder, Text, Paste.
    {
        struct Picker
        {
            const char* id;
            const char* key;
            const char* glyph;
        };
        const Picker pickers[] = {
            {"send:files", "sendTab.picker.file", "drop-file"},
            {"send:folder", "sendTab.picker.folder", "folder"},
            {"send:text", "sendTab.picker.text", "drop-message"},
            {"send:paste", "sendTab.picker.clipboard", "drop-copy"},
        };
        const double gap = 8;
        const double bw = (w - 3 * gap) / 4;
        const double bh = 40;
        for (int i = 0; i < 4; ++i) {
            const RectF rect{x + i * (bw + gap), y, bw, bh};
            rounded(rect, 10, hovered(pickers[i].id) ? p.tileHover : p.tile);
            putIcon({rect.x + 13, rect.y + 12, 16, 16}, pickers[i].glyph, p.text);
            putLabel({rect.x + 36, rect.y, rect.width - 44, rect.height}, i18n::tr(pickers[i].key), 13, kMedium, p.text);
            addHit(pickers[i].id, rect);
        }
        y += bh + 18;
    }

    // Send mode segmented control.
    {
        putLabel({x + 2, y, w, 20}, i18n::tr("sendTab.sendMode"), 12.5, kSemiBold, p.secondaryText);
        y += 24;
        const RectF track{x, y, w, 38};
        rounded(track, 10, p.tile);
        const double segW = (w - 4) / 3;
        const char* modes[] = {"sendTab.sendModes.single", "sendTab.sendModes.multiple", "sendTab.sendModes.link"};
        for (int i = 0; i < 3; ++i) {
            const RectF seg{x + 2 + i * segW, y + 2, segW - 0, 34};
            const bool active = app_->sendMode_ == i;
            if (active)
                rounded({seg.x + 2, seg.y, seg.width - 4, seg.height}, 8, p.accent);
            else if (hovered("send:mode", i))
                rounded({seg.x + 2, seg.y, seg.width - 4, seg.height}, 8, p.tileHover);
            putLabel({seg.x, seg.y, seg.width, seg.height}, i18n::tr(modes[i]), 12.5, active ? kSemiBold : kRegular,
                     active ? Color::rgb(0xFFFFFF) : p.text, 1);
            addHit("send:mode", {seg.x, seg.y, seg.width, seg.height}, i);
        }
        y += track.height + 20;
    }

    if (app_->sendMode_ != 2) {
        putLabel({x + 2, y, w - 150, 26}, i18n::tr("sendTab.nearbyDevices"), 14, kSemiBold, p.text);
        {
            const RectF scanRect{x + w - 142, y - 4, 142, 34};
            rounded(scanRect, 10, hovered("send:scan") ? p.tileHover : p.tile);
            if (app_->scanning_)
                spinRefresh({scanRect.x + 12, scanRect.y + 9, 16, 16}, p.disabledText);
            else
                putIcon({scanRect.x + 12, scanRect.y + 9, 16, 16}, "refresh", p.accent);
            putLabel({scanRect.x + 34, scanRect.y, scanRect.width - 42, scanRect.height}, i18n::tr("sendTab.scan"), 12.5,
                     kMedium, app_->scanning_ ? p.disabledText : p.text);
            addHit("send:scan", scanRect);
        }
        y += 36;

        devicesCache_ = app_->devicesForSend();
        if (devicesCache_.empty()) {
            const double textH = wrappedHeight(i18n::tr("sendTab.help"), w - 24, 12.5);
            putLabel({x + 12, y + 6, w - 24, textH + 4}, i18n::tr("sendTab.help"), 12.5, kRegular, p.disabledText, 1,
                     true, false, false, 2);
            y += textH + 22;
        } else {
            for (int i = 0; i < int(devicesCache_.size()); ++i) {
                const Device& device = devicesCache_[std::size_t(i)];
                const bool multi = app_->sendMode_ == 1;
                const bool selected = multi && app_->isMultiSelected(device.fingerprint);
                const RectF row{x, y, w, 60};
                rounded(row, metrics::cardRadius,
                        hovered("send:device", i) ? hoverColor(p.card) : p.card,
                        selected ? p.accent : kTransparent, selected ? 1.5 : 0);
                const RectF iconTile{x + 12, y + 10, 40, 40};
                rounded(iconTile, 10, p.tile);
                putIcon({iconTile.x + 10, iconTile.y + 10, 20, 20}, "drop-device",
                        device.offline ? p.disabledText : p.secondaryText);
                putLabel({x + 64, y + 8, w - 64 - 96, 22}, device.alias.empty() ? std::string("Drop") : device.alias,
                         14.5, kSemiBold, device.offline ? p.secondaryText : p.text);
                std::string sub = i18n::tr("general.offline");
                if (!device.offline && !device.channels.empty()) {
                    const Channel& channel = device.channels.front();
                    sub = channel.protocol + "://" + channel.host + ":" + std::to_string(channel.port);
                }
                putLabel({x + 64, y + 31, w - 64 - 96, 18}, sub, 12, kRegular, p.disabledText);
                addHit("send:device", row, i);

                const double starX = x + w - (multi ? 82 : 44);
                const RectF starRect{starX, y + 14, 32, 32};
                rounded(starRect, 16, hovered("send:fav", i) ? p.tileHover : kTransparent);
                putIcon({starRect.x + 8, starRect.y + 8, 16, 16},
                        device.favorite ? "drop-star-filled" : "drop-star",
                        device.favorite ? p.warning : p.secondaryText);
                addHit("send:fav", starRect, i);

                if (multi) {
                    const RectF checkRect{x + w - 44, y + 18, 24, 24};
                    if (selected) {
                        ellipse(checkRect, p.accent);
                        putIcon({checkRect.x + 5, checkRect.y + 5, 14, 14}, "check", Color::rgb(0xFFFFFF));
                    } else {
                        rounded(checkRect, 12, kTransparent, p.outline, 1.5);
                    }
                    addHit("send:device", checkRect, i);
                }
                y += 68;
            }
            y += 4;
        }

        // Multiple recipients: send to every selected target in the background.
        if (app_->sendMode_ == 1) {
            const bool canSend = !app_->multiTargets_.empty() && !app_->selection_.empty();
            const RectF sendRect{x + w - 170, y, 170, 42};
            Color bg = canSend ? p.accent : p.tile;
            if (canSend && hovered("send:multi"))
                bg = mix(p.accent, Color::rgb(0xFFFFFF), 0.12);
            rounded(sendRect, 21, bg);
            putLabel({sendRect.x + 8, sendRect.y, sendRect.width - 16, sendRect.height}, i18n::tr("sendTab.title"),
                     13.5, kSemiBold, canSend ? Color::rgb(0xFFFFFF) : p.disabledText, 1);
            if (canSend)
                addHit("send:multi", sendRect);
            y += 42 + 16;
        }

        // Manual sending.
        const RectF manual{x, y, w, 44};
        rounded(manual, 10, hovered("send:manual") ? p.tileHover : p.tile);
        putLabel({manual.x + 16, manual.y, manual.width - 52, manual.height}, i18n::tr("sendTab.manualSending"), 13, kMedium,
                 p.text);
        putIcon({manual.x + manual.width - 32, manual.y + 14, 16, 16}, "angle-right", p.secondaryText);
        addHit("send:manual", manual);
        y += manual.height + 20;
    }

    contentHeight_ = y + app_->scroll_ + 10;
}

void RootView::buildSettingsPage()
{
    const Palette p = palette();
    buildHeader(i18n::tr("settingsTab.title"), {});
    clipTop_ = app_->scroll_ > 0.5 ? viewTop() : 0;

    const RectF area = mainArea();
    const double w = std::min(std::max(200.0, area.width - 48.0), 720.0);
    const double x = area.x + (area.width - w) / 2.0;
    double y = viewTop() + 4 - app_->scroll_;
    const Settings& s = app_->settings_;
    const Color white = Color::rgb(0xFFFFFF);

    auto sectionLabel = [&](const std::string& title) {
        putLabel({x + 16, y, w - 32, 20}, title, 12, kSemiBold, p.disabledText);
        y += 28;
    };
    auto controlRect = [&](const RectF& row) {
        return RectF{row.x + row.width - 16 - 150, row.y + (row.height - 34) / 2, 150, 34};
    };
    auto rowText = [&](const RectF& row, const std::string& label, const std::string& description) {
        const double labelW = row.width - 16 - 12 - 150 - 16;
        if (description.empty()) {
            putLabel({row.x + 16, row.y, labelW, row.height}, label, 13, kRegular, p.text);
        } else {
            const double top = row.y + (row.height - 38) / 2;
            putLabel({row.x + 16, top, labelW, 20}, label, 13, kRegular, p.text);
            putLabel({row.x + 16, top + 21, labelW, 17}, description, 11.5, kRegular, p.disabledText, 0, false, true,
                     true, 2);
        }
    };
    auto card = [&](auto&& buildRows) {
        const std::size_t index = ops_.size();
        ops_.push_back({Shape::Rounded, {x, y, w, 0}, metrics::cardRadius, p.card, {}, 0, 0});
        const double top = y;
        y += 4;
        bool first = true;
        auto separate = [&] {
            if (!first)
                fillRect({x + 16, y, w - 32, 1}, p.separator);
            first = false;
        };
        struct RowApi
        {
            RootView* self;
            const Palette* p;
            const Settings* s;
            double* y;
            double x;
            double w;
            decltype(controlRect)& control;
            decltype(rowText)& text;
            decltype(separate)& sep;
            Color white;
            auto switchRow(const std::string& label, const std::string& description, bool on, const std::string& id,
                           bool enabled = true) {
                sep();
                const double h = description.empty() ? 44.0 : 56.0;
                const RectF row{x, *y, w, h};
                if (enabled && !id.empty() && self->hovered(id))
                    self->fillRect(row, p->rowHover);
                text(row, label, description);
                const RectF track{row.x + row.width - 16 - 40, row.y + (h - 24) / 2, 40, 24};
                if (enabled) {
                    self->switchControl(track, on);
                } else {
                    self->rounded(track, 12, p->text.withAlpha(0.12));
                    self->ellipse({track.x + 3, track.y + 3, 18, 18}, white.withAlpha(0.6));
                }
                if (enabled && !id.empty())
                    self->addHit(id, row);
                *y += h;
            }
            void pillRow(const std::string& label, const std::string& description, const std::string& value,
                         const std::string& id, bool chevron, const std::string& glyph) {
                sep();
                const double h = description.empty() ? 44.0 : 56.0;
                const RectF row{x, *y, w, h};
                if (!id.empty() && self->hovered(id))
                    self->fillRect(row, p->rowHover);
                text(row, label, description);
                const RectF pill = control(row);
                self->rounded(pill, 8, self->hovered(id + ":c") ? p->tileHover : p->alternate);
                if (!glyph.empty() && value.empty()) {
                    self->putIcon({pill.x + 12, pill.y + 9, 16, 16}, glyph, p->text);
                    self->putIcon({pill.x + pill.width - 26, pill.y + 10, 14, 14}, "chevron-down", p->secondaryText);
                } else if (chevron) {
                    self->putLabel({pill.x + 10, pill.y, pill.width - 34, pill.height}, value, 13, kRegular, p->text, 0);
                    self->putIcon({pill.x + pill.width - 26, pill.y + 10, 14, 14}, "chevron-down", p->secondaryText);
                } else {
                    self->putLabel({pill.x + 10, pill.y, pill.width - 20, pill.height}, value, 13, kRegular, p->text,
                                   1, false, true, true, 1);
                }
                if (!id.empty())
                    self->addHit(id, pill);
                *y += h;
            }
            void buttonRow(const std::string& label, const std::string& value, const std::string& id) {
                sep();
                const double h = 44;
                const RectF row{x, *y, w, h};
                if (!id.empty() && self->hovered(id))
                    self->fillRect(row, p->rowHover);
                text(row, label, {});
                const double cw = 17;
                self->putLabel({row.x + row.width - 16 - cw - 4 - 170, row.y, 170, h}, value, 13, kRegular,
                               p->disabledText, 2);
                self->putIcon({row.x + row.width - 16 - cw, row.y + (h - cw) / 2, cw, cw}, "chevron-right",
                              p->disabledText);
                if (!id.empty())
                    self->addHit(id, row);
                *y += h;
            }
            void editRow(const std::string& label, const std::string& value, const std::string& id) {
                sep();
                const double h = 44;
                const RectF row{x, *y, w, h};
                if (self->hovered(id))
                    self->fillRect(row, p->rowHover);
                text(row, label, {});
                const RectF pill = control(row);
                self->rounded(pill, 8, self->hovered(id) ? p->tileHover : p->alternate);
                self->putLabel({pill.x + 10, pill.y, pill.width - 20, pill.height}, value, 13, kRegular, p->text, 1,
                               false, true, true, 1);
                self->addHit(id, row);
                *y += h;
            }
            void fieldRow(const std::string& label, TextField* field) {
                sep();
                const double h = 44;
                const RectF row{x, *y, w, h};
                text(row, label, {});
                const RectF pill = control(row);
                self->rounded(pill, 8, p->alternate);
                if (field && (self->clipTop_ <= 0 || pill.y >= self->clipTop_ - 0.5)) {
                    field->setVisible(true);
                    field->setGeometry(pill);
                }
                *y += h;
            }
        };
        RowApi api{this, &p, &s, &y, x, w, controlRect, rowText, separate, white};
        buildRows(api);
        y += 4;
        ops_[index].rect.height = y - top;
        y += 24;
    };

    // General.
    sectionLabel(i18n::tr("settingsTab.general.title"));
    card([&](auto& r) {
        r.pillRow(i18n::tr("settingsTab.general.brightness"), {}, i18n::tr("settingsTab.general.brightnessOptions." + s.theme),
                  "set:theme", false, {});
        const std::string colorValue = s.colorMode == "system" ? i18n::tr("settingsTab.general.colorOptions.system")
            : s.colorMode == "oled"                           ? i18n::tr("settingsTab.general.colorOptions.oled")
                                                              : std::string("Drop");
        r.pillRow(i18n::tr("settingsTab.general.color"), {}, colorValue, "set:color", false, {});
        std::string langValue = i18n::tr("settingsTab.general.languageOptions.system");
        if (!s.locale.empty()) {
            langValue = cutefish::base::Locale::languageName(s.locale, i18n::locale() == "en" ? "en" : i18n::locale());
            if (langValue.empty())
                langValue = s.locale;
        }
        r.editRow(i18n::tr("settingsTab.general.language"), langValue, "set:lang");
        r.switchRow(i18n::tr("settingsTab.general.alwaysOnTop"), i18n::tr("settingsTab.general.alwaysOnTopUnavailable"),
                    false, {}, false);
        r.switchRow(i18n::tr("settingsTab.general.minimizeToTray"), {}, s.minimizeToTray, "set:tray");
        r.switchRow(i18n::tr("settingsTab.general.launchAtStartup"), {}, app_->autoStart_, "set:autostart");
        if (app_->autoStart_)
            r.switchRow(i18n::tr("settingsTab.general.launchMinimized"), {}, s.autoStartLaunchHidden,
                        "set:autostarthidden");
        if (s.advancedSettings)
            r.switchRow(i18n::tr("settingsTab.general.softwareRendering"),
                        i18n::tr("settingsTab.general.softwareRenderingDescription"), s.softwareRendering, "set:software");
        r.switchRow(i18n::tr("settingsTab.general.animations"), {}, s.enableAnimations, "set:animations");
    });

    // Receive.
    sectionLabel(i18n::tr("settingsTab.receive.title"));
    card([&](auto& r) {
        r.switchRow(i18n::tr("settingsTab.receive.quickSave"), {}, s.quickSave == QuickSaveMode::On, "set:quicksave");
        r.switchRow(i18n::tr("settingsTab.receive.quickSaveFromFavorites"), {}, s.quickSave == QuickSaveMode::Favorites,
                    "set:quickfav");
        r.switchRow(i18n::tr("settingsTab.receive.requirePin"), {}, !s.receivePin.empty(), "set:pin");
        const bool custom = !s.destinationDir.empty();
        r.editRow(i18n::tr("settingsTab.receive.destination"),
                  custom ? baseName(s.destinationDir) : i18n::tr("settingsTab.receive.downloads"), "set:destination");
        r.switchRow(i18n::tr("settingsTab.receive.autoFinish"), {}, s.autoFinish, "set:autofinish");
        r.switchRow(i18n::tr("settingsTab.receive.saveToHistory"), {}, s.saveToHistory, "set:history");
        if (s.advancedSettings)
            r.switchRow(i18n::tr("settingsTab.receive.verifyChecksums"), {}, s.verifyChecksums, "set:verify");
    });

    // Send (advanced only).
    if (s.advancedSettings) {
        sectionLabel(i18n::tr("settingsTab.send.title"));
        card([&](auto& r) {
            r.switchRow(i18n::tr("settingsTab.send.shareViaLinkAutoAccept"), {}, s.shareViaLinkAutoAccept, "set:sendlauto");
            r.switchRow(i18n::tr("settingsTab.send.createChecksums"), {}, s.createChecksums, "set:checksums");
        });
    }

    // Network.
    sectionLabel(i18n::tr("settingsTab.network.title"));
    card([&](auto& r) {
        if (app_->serverNeedsRestart()) {
            r.sep();
            const RectF row{x, y, w, 32};
            putLabel({row.x + 16, row.y, row.width - 32, row.height}, i18n::tr("settingsTab.network.needRestart"), 12.5,
                     kRegular, p.warning);
            y += 32;
        }
        r.sep();
        {
            const double h = 44;
            const RectF row{x, y, w, h};
            const std::string label = i18n::tr("settingsTab.network.server")
                + (app_->serverRunning_ ? std::string() : " (" + i18n::tr("general.offline") + ")");
            r.text(row, label, {});
            const RectF box = controlRect(row);
            rounded(box, 8, p.alternate);
            const RectF startRect{box.x, box.y, box.width / 2, box.height};
            const RectF stopRect{box.x + box.width / 2, box.y, box.width / 2, box.height};
            const std::string startId = app_->serverRunning_ ? std::string("set:serverrestart") : std::string("set:serverstart");
            if (hovered(startId))
                rounded(startRect, 8, p.tileHover);
            putIcon({startRect.x + startRect.width / 2 - 10, startRect.y + 7, 20, 20},
                    app_->serverRunning_ ? "refresh" : "drop-play", p.text);
            addHit(startId, startRect);
            if (app_->serverRunning_ && hovered("set:serverstop"))
                rounded(stopRect, 8, p.tileHover);
            putIcon({stopRect.x + stopRect.width / 2 - 9, stopRect.y + 8, 18, 18}, "stop",
                    app_->serverRunning_ ? p.text : p.disabledText);
            if (app_->serverRunning_)
                addHit("set:serverstop", stopRect);
            y += h;
        }
        r.editRow(i18n::tr("settingsTab.network.alias"), s.alias, "set:alias");
        if (s.advancedSettings) {
            std::string typeGlyph = "drop-device-desktop";
            if (s.deviceType == "mobile")
                typeGlyph = "drop-device-mobile";
            else if (s.deviceType == "web")
                typeGlyph = "drop-device-web";
            else if (s.deviceType == "headless")
                typeGlyph = "drop-device-headless";
            else if (s.deviceType == "server")
                typeGlyph = "drop-device-server";
            if (typeGlyph == "drop-device-web")
                typeGlyph = "drop-globe";
            r.pillRow(i18n::tr("settingsTab.network.deviceType"), {}, {}, "set:deviceType", true, typeGlyph);
            r.fieldRow(i18n::tr("settingsTab.network.deviceModel"), app_->modelField);
            r.fieldRow(i18n::tr("settingsTab.network.port"), app_->portField);
            r.buttonRow(i18n::tr("settingsTab.network.network"),
                        i18n::tr(s.networkWhitelist.empty() ? "settingsTab.network.networkOptions.all"
                                                           : "settingsTab.network.networkOptions.filtered"),
                        "set:network");
            r.fieldRow(i18n::tr("settingsTab.network.discoveryTimeout"), app_->timeoutField);
            r.switchRow(i18n::tr("settingsTab.network.encryption"), {}, s.https, "set:https");
            r.fieldRow(i18n::tr("settingsTab.network.multicastGroup"), app_->multicastField);
        }
    });
    y -= 24;
    if (s.port != 53317) {
        const std::string warning = i18n::format(i18n::tr("settingsTab.network.portWarning"), {{"defaultPort", "53317"}});
        const double h = wrappedHeight(warning, w - 32, 12);
        putLabel({x + 16, y, w - 32, h + 2}, warning, 12, kRegular, p.disabledText, 0, true, false, false, 2);
        y += h + 6;
    }
    if (s.multicastGroup != "224.0.0.167") {
        const std::string warning = i18n::format(i18n::tr("settingsTab.network.multicastGroupWarning"),
                                                 {{"defaultMulticast", "224.0.0.167"}});
        const double h = wrappedHeight(warning, w - 32, 12);
        putLabel({x + 16, y, w - 32, h + 2}, warning, 12, kRegular, p.disabledText, 0, true, false, false, 2);
        y += h + 6;
    }
    if (s.port != 53317 || s.multicastGroup != "224.0.0.167")
        y += 4;
    y += 24;

    // Other.
    sectionLabel(i18n::tr("settingsTab.other.title"));
    card([&](auto& r) {
        r.buttonRow(i18n::tr("aboutPage.title"), i18n::tr("general.open"), "set:about");
        r.buttonRow(i18n::tr("settingsTab.other.support"), i18n::tr("settingsTab.other.donate"), "set:donate");
        r.buttonRow(i18n::tr("settingsTab.other.privacyPolicy"), i18n::tr("general.open"), "set:privacy");
    });
    y -= 12;

    // Advanced settings checkbox, right aligned.
    {
        const std::string label = i18n::tr("settingsTab.advancedSettings");
        const double labelW = textWidth(label, 13, kRegular);
        const double cbX = x + w - 10 - 18;
        const double cbY = y + 2;
        putLabel({cbX - 5 - labelW - 2, y - 2, labelW + 2, 24}, label, 13, kRegular, p.text, 2);
        checkbox({cbX, cbY, 18, 18}, s.advancedSettings);
        addHit("set:advanced", {cbX - 5 - labelW - 8, y - 4, labelW + 18 + 20, 30});
        y += 34;
    }

    // Footer.
    y += 28;
    const double cx = x + w / 2;
    rounded({cx - 22, y, 44, 44}, 13.2, p.accent);
    orbitMark({cx - 15, y + 7, 30, 30}, white);
    y += 44 + 8;
    putLabel({x, y, w, 20}, "Drop", 15, kBold, p.text, 1);
    y += 22;
    putLabel({x, y, w, 18}, "Version: 2.2", 12, kRegular, p.disabledText, 1);
    y += 18 + 6;
    {
        const std::string label = i18n::tr("changelogPage.title");
        const double labelW = textWidth(label, 13, kMedium);
        const double contentW = 16 + 8 + labelW;
        const RectF btn{cx - contentW / 2 - 12, y, contentW + 24, 32};
        if (hovered("set:changelog"))
            rounded(btn, 8, p.rowHover);
        putIcon({btn.x + 12, btn.y + 8, 16, 16}, "drop-history", p.accent);
        putLabel({btn.x + 12 + 16 + 8, btn.y, labelW + 2, btn.height}, label, 13, kMedium, p.accent);
        addHit("set:changelog", btn);
        y += 32 + 4;
    }
    putLabel({x, y, w, 18}, "\u00A9 2027 Tien Nam Do", 11.5, kRegular, p.disabledText, 1);
    y += 18;

    contentHeight_ = y + 32 + app_->scroll_;
}

void RootView::buildReceiveRequest()
{
    const Palette p = palette();
    const double x = columnLeft();
    const double w = columnWidth();
    const ReceiveSession& r = app_->receive_;

    bool isLink = false;
    if (!r.message.empty())
        isLink = startsWith(r.message, "http://") || startsWith(r.message, "https://");
    const bool showMessage = r.messageRequest && !r.message.empty();
    std::string subtitle;
    if (showMessage)
        subtitle = isLink ? i18n::tr("receivePage.subTitleLink") : i18n::tr("receivePage.subTitleMessage");
    else
        subtitle = i18n::trn("receivePage.subTitle", r.files.size());
    buildHeader(r.alias.empty() ? i18n::tr("appName") : r.alias, subtitle);
    clipTop_ = app_->scroll_ > 0.5 ? viewTop() : 0;
    double y = viewTop() - app_->scroll_;

    auto pill = [&](const RectF& rect, const std::string& id, const std::string& text, const std::string& glyph,
                    bool primary, bool destructive = false) {
        const bool hov = hovered(id);
        Color bg = primary ? p.accent : p.tile;
        if (hov)
            bg = primary ? mix(p.accent, Color::rgb(0xFFFFFF), 0.12) : p.tileHover;
        rounded(rect, rect.height / 2, bg);
        const Color fg = primary ? Color::rgb(0xFFFFFF) : destructive ? p.destructive : p.text;
        if (!glyph.empty()) {
            putIcon({rect.x + 16, rect.y + (rect.height - 16) / 2, 16, 16}, glyph, fg);
            putLabel({rect.x + 40, rect.y, rect.width - 52, rect.height}, text, 13.5, kMedium, fg, 1);
        } else {
            putLabel({rect.x + 8, rect.y, rect.width - 16, rect.height}, text, 13.5, kSemiBold, fg, 1);
        }
        addHit(id, rect);
    };

    if (r.status == RecvStatus::CanceledBySender) {
        const RectF card{x, y, w, 120};
        rounded(card, metrics::cardRadius, p.card);
        putLabel({card.x + 20, card.y + 22, card.width - 40, 28}, i18n::tr("receivePage.canceled"), 14, kMedium, p.text, 1);
        pill({card.x + card.width / 2 - 60, card.y + 64, 120, 38}, "req:close", i18n::tr("general.close"), {}, true);
        contentHeight_ = card.bottom() + 30 + app_->scroll_;
        return;
    }

    if (showMessage) {
        const double textWidth = w - 40;
        const double textHeight = wrappedHeight(r.message, textWidth, 15);
        const RectF card{x, y, w, 36 + textHeight};
        rounded(card, metrics::cardRadius, p.card);
        putLabel({x + 20, y + 18, textWidth, textHeight + 4}, r.message, 15, kRegular, p.text, 0, true, false, false, 12);
        y += card.height + 14;

        if (isLink) {
            const RectF copyRect{x, y, 112, 38};
            rounded(copyRect, 19, hovered("req:copy") ? p.tileHover : p.tile);
            putIcon({copyRect.x + 16, copyRect.y + 11, 16, 16}, "drop-copy", p.text);
            putLabel({copyRect.x + 40, copyRect.y, copyRect.width - 48, copyRect.height}, i18n::tr("general.copy"), 13,
                     kMedium, p.text);
            addHit("req:copy", copyRect);
            const RectF openRect{x + 124, y, 112, 38};
            rounded(openRect, 19, hovered("req:openlink") ? p.tileHover : p.tile);
            putIcon({openRect.x + 16, openRect.y + 11, 16, 16}, "drop-external", p.accent);
            putLabel({openRect.x + 40, openRect.y, openRect.width - 48, openRect.height}, i18n::tr("general.open"), 13,
                     kMedium, p.accent);
            addHit("req:openlink", openRect);
            y += 38 + 14;
        }
        const double buttonsY = std::max(y, std::min(y + 8, viewBottom() - 56.0));
        pill({x + w - 300, buttonsY, 140, 42}, "req:decline", i18n::tr("general.decline"), {}, false, true);
        pill({x + w - 150, buttonsY, 150, 42}, "req:accept", i18n::tr("general.accept"), "check", true);
        contentHeight_ = buttonsY + 42 + 30 + app_->scroll_;
        return;
    }

    // File list request.
    const int count = int(r.files.size());
    const double listH = 8 + 50.0 * count;
    const RectF listCard{x, y, w, std::min(listH, 330.0)};
    rounded(listCard, metrics::cardRadius, p.card);
    // When there are many files the list clips; it scrolls with the page.
    double ry = y + 4;
    for (int i = 0; i < count; ++i) {
        if (ry + 50 > viewBottom() - 70)
            break;
        const ReceiveFileState& file = r.files[std::size_t(i)];
        const RectF iconTile{x + 14, ry + 9, 32, 32};
        rounded(iconTile, 9, p.tile);
        putIcon({iconTile.x + 7, iconTile.y + 7, 18, 18}, fileTypeGlyph(file.dto.fileType), p.secondaryText);
        putLabel({x + 56, ry + 6, w - 56 - 24, 20}, file.dto.fileName, 13.5, kRegular, p.text);
        putLabel({x + 56, ry + 26, w - 56 - 24, 16}, formatSize(file.dto.size), 11.5, kRegular, p.disabledText);
        ry += 50;
    }
    y += listCard.height + 16;
    if (count > 10) {
        putLabel({x + 4, y - 8, w - 8, 18}, i18n::format(i18n::tr("progressPage.total.count"),
                                                         {{"curr", std::to_string(count)}, {"n", std::to_string(count)}}),
                 12, kRegular, p.disabledText, 2);
        y += 12;
    }
    pill({x + w - 300, y, 140, 42}, "req:decline", i18n::tr("general.decline"), {}, false, true);
    pill({x + w - 150, y, 150, 42}, "req:accept", i18n::tr("general.accept"), "check", true);
    contentHeight_ = y + 42 + 30 + app_->scroll_;
}

void RootView::buildReceiveProgress()
{
    const Palette p = palette();
    const double x = columnLeft();
    const double w = columnWidth();
    const ReceiveSession& r = app_->receive_;

    buildHeader(i18n::tr("progressPage.titleReceiving"), r.alias.empty() ? std::string("Drop") : r.alias);
    clipTop_ = app_->scroll_ > 0.5 ? viewTop() : 0;
    double y = viewTop() - app_->scroll_;

    auto pill = [&](const RectF& rect, const std::string& id, const std::string& text, bool primary,
                    bool destructive = false) {
        Color bg = primary ? p.accent : p.tile;
        if (hovered(id))
            bg = primary ? mix(p.accent, Color::rgb(0xFFFFFF), 0.12) : p.tileHover;
        rounded(rect, rect.height / 2, bg);
        const Color fg = primary ? Color::rgb(0xFFFFFF) : destructive ? p.destructive : p.text;
        putLabel({rect.x + 8, rect.y, rect.width - 16, rect.height}, text, 13.5, kSemiBold, fg, 1);
        addHit(id, rect);
    };

    int accepted = 0;
    int done = 0;
    int failed = 0;
    uint64_t totalSize = 0;
    double sent = 0;
    for (const ReceiveFileState& file : r.files) {
        if (!file.accepted)
            continue;
        ++accepted;
        totalSize += file.dto.size;
        if (file.status == TransferStatus::Finished) {
            ++done;
            sent += double(file.dto.size);
        } else if (file.status == TransferStatus::Failed) {
            ++failed;
            sent += double(file.dto.size) * file.progress;
        } else if (file.status == TransferStatus::Sending) {
            sent += double(file.dto.size) * file.progress;
        }
    }
    const double fraction = totalSize > 0 ? sent / double(totalSize) : (done >= accepted && accepted > 0 ? 1.0 : 0.0);

    const bool canceled = r.status == RecvStatus::CanceledBySender;
    bool finished = r.status == RecvStatus::Finished;

    // Total progress card.
    const RectF totalCard{x, y, w, 92};
    rounded(totalCard, metrics::cardRadius, p.card);
    std::string title = i18n::format(i18n::tr("progressPage.total.count"),
                                     {{"curr", std::to_string(done)}, {"n", std::to_string(accepted)}});
    putLabel({totalCard.x + 16, totalCard.y + 10, totalCard.width - 100, 22}, title, 13, kSemiBold, p.text);
    putLabel({totalCard.x + totalCard.width - 90, totalCard.y + 10, 74, 22},
             std::to_string(int(fraction * 100 + 0.5)) + "%", 13, kMedium, p.secondaryText, 2);
    progressBar({totalCard.x + 16, totalCard.y + 40, totalCard.width - 32, 6}, fraction, p.tile, p.accent);
    const std::string sizeLine = i18n::format(i18n::tr("progressPage.total.size"),
                                              {{"curr", formatSize(uint64_t(sent))}, {"n", formatSize(totalSize)}});
    putLabel({totalCard.x + 16, totalCard.y + 56, totalCard.width - 32, 20}, sizeLine, 12, kRegular, p.disabledText);
    y += totalCard.height + 12;

    // File list card.
    if (accepted > 0) {
        const double listH = 8 + 52.0 * accepted;
        rounded({x, y, w, listH}, metrics::cardRadius, p.card);
        double ry = y + 4;
        for (const ReceiveFileState& file : r.files) {
            if (!file.accepted)
                continue;
            const RectF iconTile{x + 12, ry + 9, 32, 32};
            rounded(iconTile, 9, p.tile);
            putIcon({iconTile.x + 7, iconTile.y + 7, 18, 18}, fileTypeGlyph(file.dto.fileType), p.secondaryText);
            putLabel({x + 54, ry + 5, w - 54 - 92, 20}, file.dto.fileName, 13, kRegular, p.text);
            if (file.status == TransferStatus::Sending)
                progressBar({x + 54, ry + 33, w - 54 - 92, 4}, file.progress, p.tile, p.accent);
            else if (file.status == TransferStatus::Finished)
                putLabel({x + 54, ry + 28, w - 54 - 92, 16}, formatSize(file.dto.size), 11.5, kRegular, p.disabledText);
            else if (file.status == TransferStatus::Failed)
                putLabel({x + 54, ry + 28, w - 54 - 92, 16},
                         file.error.empty() ? i18n::tr("general.error") : file.error, 11.5, kRegular, p.destructive);

            const double rightX = x + w - 72;
            if (file.status == TransferStatus::Finished) {
                putIcon({rightX + 10, ry + 17, 18, 18}, "check", p.green);
            } else if (file.status == TransferStatus::Failed) {
                putIcon({rightX + 10, ry + 17, 18, 18}, "close", p.destructive);
            } else if (file.status == TransferStatus::Sending) {
                putLabel({rightX, ry + 8, 44, 32},
                         std::to_string(int(file.progress * 100)) + "%", 12, kMedium, p.secondaryText, 2);
            } else {
                putLabel({rightX, ry + 8, 44, 32}, i18n::tr("general.queue"), 11.5, kRegular, p.disabledText, 2);
            }
            ry += 52;
        }
        y += listH + 16;
    }

    if (canceled) {
        putLabel({x + 4, y, w - 8, 24}, i18n::tr("progressPage.total.title.canceledSender"), 13, kMedium, p.secondaryText);
        y += 30;
    } else if (r.status == RecvStatus::FinishedWithErrors) {
        putLabel({x + 4, y, w - 8, 24}, i18n::tr("progressPage.total.title.finishedError"), 13, kMedium, p.destructive);
        y += 30;
    }

    if (r.status == RecvStatus::Sending) {
        pill({x + w - 140, y, 140, 42}, "recvprog:cancel", i18n::tr("general.cancel"), false, true);
    } else {
        if (finished || r.status == RecvStatus::FinishedWithErrors) {
            pill({x + w - 300, y, 140, 42}, "recvprog:open", i18n::tr("general.open"), false);
            pill({x + w - 150, y, 150, 42}, "recvprog:done", i18n::tr("general.done"), true);
        } else {
            pill({x + w - 150, y, 150, 42}, "recvprog:done", i18n::tr("general.close"), true);
        }
    }
    contentHeight_ = y + 42 + 30 + app_->scroll_;
}

void RootView::buildSendProgress()
{
    const Palette p = palette();
    const double x = columnLeft();
    const double w = columnWidth();
    const SendSession* s = app_->activeSend();
    if (!s)
        return;

    buildHeader(i18n::tr("progressPage.titleSending"), s->target.alias.empty() ? std::string("Drop") : s->target.alias);
    clipTop_ = app_->scroll_ > 0.5 ? viewTop() : 0;
    double y = viewTop() - app_->scroll_;

    auto pill = [&](const RectF& rect, const std::string& id, const std::string& text, bool primary,
                    bool destructive = false) {
        Color bg = primary ? p.accent : p.tile;
        if (hovered(id))
            bg = primary ? mix(p.accent, Color::rgb(0xFFFFFF), 0.12) : p.tileHover;
        rounded(rect, rect.height / 2, bg);
        const Color fg = primary ? Color::rgb(0xFFFFFF) : destructive ? p.destructive : p.text;
        putLabel({rect.x + 8, rect.y, rect.width - 16, rect.height}, text, 13.5, kSemiBold, fg, 1);
        addHit(id, rect);
    };

    int total = int(s->files.size());
    int done = 0;
    int failed = 0;
    uint64_t totalSize = 0;
    double sent = 0;
    double hashSum = 0;
    for (const SendFileState& file : s->files) {
        totalSize += file.file.size;
        hashSum += file.file.hashed ? 1.0 : file.file.hashProgress;
        switch (file.status) {
        case TransferStatus::Finished:
            ++done;
            sent += double(file.file.size);
            break;
        case TransferStatus::Failed:
            ++failed;
            sent += double(file.file.size) * file.progress;
            break;
        case TransferStatus::Sending:
            sent += double(file.file.size) * file.progress;
            break;
        default:
            break;
        }
    }
    const double fraction = totalSize > 0 ? sent / double(totalSize)
        : done + failed >= total && total > 0                ? 1.0
                                                             : 0.0;

    if (s->status == SendStatus::Preparing) {
        const int current = std::clamp(s->hashIndex + 1, 1, std::max(1, total));
        const std::string text = i18n::format(i18n::tr("sendPage.calculatingChecksum"),
                                              {{"curr", std::to_string(current)}, {"n", std::to_string(total)}});
        const RectF card{x, y, w, 84};
        rounded(card, metrics::cardRadius, p.card);
        putLabel({card.x + 16, card.y + 14, card.width - 90, 22}, text, 13.5, kMedium, p.text);
        putLabel({card.x + card.width - 80, card.y + 14, 64, 22},
                 std::to_string(int((total > 0 ? hashSum / total : 0.0) * 100)) + "%", 13, kRegular, p.disabledText, 2);
        progressBar({card.x + 16, card.y + 48, card.width - 32, 6}, total > 0 ? hashSum / total : 0.0, p.tile, p.accent);
        y += card.height + 16;
        pill({x + w - 140, y, 140, 42}, "sendprog:cancel", i18n::tr("general.cancel"), false, true);
        contentHeight_ = y + 42 + 30 + app_->scroll_;
        return;
    }

    if (s->status == SendStatus::Waiting) {
        const RectF card{x, y, w, 84};
        rounded(card, metrics::cardRadius, p.card);
        putLabel({card.x + 16, card.y + 14, card.width - 32, 22}, i18n::tr("sendPage.waiting"), 13.5, kMedium, p.text, 1);
        progressBar({card.x + 16, card.y + 48, card.width - 32, 6}, 0.35, p.tile, p.accent);
        y += card.height + 16;
        pill({x + w - 140, y, 140, 42}, "sendprog:cancel", i18n::tr("general.cancel"), false, true);
        contentHeight_ = y + 42 + 30 + app_->scroll_;
        return;
    }

    const bool sending = s->status == SendStatus::Sending;
    std::string totalTitle;
    if (sending) {
        double remaining = s->speed > 1 ? (double(totalSize) - sent) / s->speed : -1;
        totalTitle = i18n::format(i18n::tr("progressPage.total.title.sending"), {{"time", formatRemaining(remaining)}});
    } else {
        totalTitle = i18n::format(i18n::tr("progressPage.total.count"),
                                  {{"curr", std::to_string(done)}, {"n", std::to_string(total)}});
    }

    const RectF totalCard{x, y, w, sending ? 112.0 : 92.0};
    rounded(totalCard, metrics::cardRadius, p.card);
    putLabel({totalCard.x + 16, totalCard.y + 10, totalCard.width - 100, 22}, totalTitle, 13, kSemiBold, p.text);
    putLabel({totalCard.x + totalCard.width - 90, totalCard.y + 10, 74, 22},
             std::to_string(int(fraction * 100 + 0.5)) + "%", 13, kMedium, p.secondaryText, 2);
    progressBar({totalCard.x + 16, totalCard.y + 40, totalCard.width - 32, 6}, fraction, p.tile, p.accent);
    const std::string sizeLine = i18n::format(i18n::tr("progressPage.total.size"),
                                              {{"curr", formatSize(uint64_t(sent))}, {"n", formatSize(totalSize)}});
    putLabel({totalCard.x + 16, totalCard.y + 56, totalCard.width - 32, 20}, sizeLine, 12, kRegular, p.disabledText);
    if (sending) {
        const std::string speedText = i18n::format(i18n::tr("progressPage.total.speed"), {{"speed", formatSize(uint64_t(s->speed))}});
        putLabel({totalCard.x + 16, totalCard.y + 80, totalCard.width - 32, 20}, speedText, 12, kRegular, p.disabledText);
    }
    y += totalCard.height + 12;

    if (total > 0) {
        const double listH = 8 + 52.0 * total;
        rounded({x, y, w, listH}, metrics::cardRadius, p.card);
        double ry = y + 4;
        for (const SendFileState& file : s->files) {
            const RectF iconTile{x + 12, ry + 9, 32, 32};
            rounded(iconTile, 9, p.tile);
            putIcon({iconTile.x + 7, iconTile.y + 7, 18, 18},
                    file.file.isMessage ? std::string("drop-message") : fileTypeGlyph(file.file.fileType),
                    file.file.isMessage ? p.accent : p.secondaryText);
            putLabel({x + 54, ry + 5, w - 54 - 92, 20}, file.file.isMessage ? file.file.messageText : file.file.name, 13,
                     kRegular, p.text);
            if (file.status == TransferStatus::Sending)
                progressBar({x + 54, ry + 33, w - 54 - 92, 4}, file.progress, p.tile, p.accent);
            else if (file.status == TransferStatus::Failed)
                putLabel({x + 54, ry + 28, w - 54 - 92, 16},
                         file.error.empty() ? i18n::tr("general.error") : file.error, 11.5, kRegular, p.destructive);
            else
                putLabel({x + 54, ry + 28, w - 54 - 92, 16}, formatSize(file.file.size), 11.5, kRegular, p.disabledText);

            const double rightX = x + w - 72;
            if (file.status == TransferStatus::Finished) {
                putIcon({rightX + 10, ry + 17, 18, 18}, "check", p.green);
            } else if (file.status == TransferStatus::Failed) {
                putIcon({rightX + 10, ry + 17, 18, 18}, "close", p.destructive);
            } else if (file.status == TransferStatus::Skipped) {
                putLabel({rightX, ry + 8, 44, 32}, i18n::tr("general.skipped"), 11.5, kRegular, p.disabledText, 2);
            } else if (file.status == TransferStatus::Sending) {
                putLabel({rightX, ry + 8, 44, 32}, std::to_string(int(file.progress * 100)) + "%", 12, kMedium,
                         p.secondaryText, 2);
            } else {
                putLabel({rightX, ry + 8, 44, 32}, i18n::tr("general.queue"), 11.5, kRegular, p.disabledText, 2);
            }
            ry += 52;
        }
        y += listH + 16;
    }

    std::string terminal;
    Color terminalColor = p.secondaryText;
    switch (s->status) {
    case SendStatus::FinishedWithErrors:
        terminal = i18n::tr("progressPage.total.title.finishedError");
        terminalColor = p.destructive;
        break;
    case SendStatus::Declined:
        terminal = i18n::tr("sendPage.rejected");
        terminalColor = p.destructive;
        break;
    case SendStatus::RecipientBusy:
        terminal = i18n::tr("sendPage.busy");
        terminalColor = p.warning;
        break;
    case SendStatus::TooManyAttempts:
        terminal = i18n::tr("sendPage.tooManyAttempts");
        terminalColor = p.destructive;
        break;
    case SendStatus::CanceledBySender:
        terminal = i18n::tr("progressPage.total.title.canceledSender");
        break;
    case SendStatus::CanceledByReceiver:
        terminal = i18n::tr("progressPage.total.title.canceledReceiver");
        break;
    case SendStatus::Failed:
        terminal = s->error.empty() ? i18n::tr("general.error") : s->error;
        terminalColor = p.destructive;
        break;
    default:
        break;
    }
    if (!terminal.empty()) {
        putLabel({x + 4, y, w - 8, 24}, terminal, 13, kMedium, terminalColor);
        y += 30;
    } else if (failed > 0 && !sending) {
        putLabel({x + 4, y, w - 8, 24}, i18n::tr("progressPage.total.title.finishedError"), 13, kMedium, p.destructive);
        y += 30;
    }

    if (sending) {
        pill({x + w - 140, y, 140, 42}, "sendprog:cancel", i18n::tr("general.cancel"), false, true);
    } else {
        pill({x + w - 150, y, 150, 42}, "sendprog:done", i18n::tr("general.done"), true);
    }
    contentHeight_ = y + 42 + 30 + app_->scroll_;
}

void RootView::buildWebPage()
{
    const Palette p = palette();
    const bool download = app_->overlay_ == Overlay::WebShare;
    clipTop_ = app_->scroll_ > 0.5 ? 48.0 : 0;
    const double x = pushedLeft();
    const double w = pushedWidth();

    if (!app_->webError_.empty()) {
        const double cy = 48 + (localRect().height - 48) / 2;
        putLabel({x, cy - 60, w, 28}, i18n::tr("webSharePage.error"), 15, kBold, p.destructive, 1);
        const double h = wrappedHeight(app_->webError_, w, 13);
        putLabel({x, cy - 24, w, h + 4}, app_->webError_, 13, kRegular, p.secondaryText, 1, true, false, false, 4);
        contentHeight_ = localRect().height + app_->scroll_;
        return;
    }

    if (!app_->webRunning_) {
        const double cy = 48 + (localRect().height - 48) / 2;
        spinner({x + w / 2 - 14, cy - 44, 28, 28}, p.accent);
        putLabel({x, cy + 2, w, 24}, i18n::tr("webSharePage.loading"), 15, kBold, p.text, 1);
        contentHeight_ = localRect().height + app_->scroll_;
        return;
    }

    double y = 48 + 30 - app_->scroll_;
    webUrlsCache_ = app_->webUrls();
    const int urlCount = int(webUrlsCache_.size());
    putLabel({x, y, w, 20},
             i18n::tr(urlCount == 1 ? "webSharePage.openLink.one" : "webSharePage.openLink.other"), 14.5, kMedium,
             p.text);
    y += 30;

    // Link card: each row is a URL followed by copy, QR and TV buttons.
    const double rowH = 34;
    const RectF card{x, y, w, 20 + rowH * urlCount};
    rounded(card, 12, p.alternate);
    for (int i = 0; i < urlCount; ++i) {
        const std::string& url = webUrlsCache_[std::size_t(i)];
        const RectF row{card.x + 10, card.y + 10 + i * rowH, card.width - 20, rowH};
        const double textW = std::max(40.0, row.width - 10 - 5 - 3 * 32);
        putLabel({row.x + 5, row.y, textW, row.height}, url, 14, kRegular, p.text, 0, false, true, true, 1);
        const double urlW = std::min(textWidth(url, 14, kRegular), textW);
        const double bx = row.x + 5 + urlW + 5;
        const double by = row.y + (row.height - 24) / 2;
        auto linkButton = [&](double atX, const std::string& id, const std::string& glyph) {
            const RectF r{atX, by, 30, 24};
            if (hovered(id, i))
                rounded(r, 6, p.tileHover);
            putIcon({r.x + 7, r.y + 4, 16, 16}, glyph, p.text);
            addHit(id, r, i);
        };
        linkButton(bx, "web:copy", "drop-copy");
        linkButton(bx + 32, "web:qr", "drop-qr");
        linkButton(bx + 64, "web:tv", "drop-tv");
    }
    y = card.y + card.height + 28;

    // Checkboxes: encryption, auto accept and require PIN.
    auto checkRow = [&](const std::string& label, bool on, const std::string& id) {
        const RectF row{x, y, w, 40};
        if (hovered(id))
            rounded(row, 8, p.rowHover);
        const double labelW = textWidth(label, 13.5, kSemiBold);
        putLabel({row.x, row.y, labelW + 2, row.height}, label, 13.5, kSemiBold, p.text);
        checkbox({row.x + labelW + 10, row.y + (row.height - 18) / 2, 18, 18}, on);
        addHit(id, {row.x - 4, row.y, labelW + 10 + 18 + 12, row.height});
        y += row.height;
    };
    checkRow(i18n::tr("webSharePage.encryption"), app_->webHttps_, "web:enc");
    if (app_->webHttps_) {
        const std::string hint = i18n::tr("webSharePage.encryptionHint");
        const double h = wrappedHeight(hint, w, 13);
        putLabel({x, y, w, h + 2}, hint, 13, kRegular, p.warning, 0, true, false, false, 3);
        y += h + 6;
    }
    const bool autoAccept = download ? app_->settings_.shareViaLinkAutoAccept : app_->settings_.receiveViaLinkAutoAccept;
    checkRow(i18n::tr("webSharePage.autoAccept"), autoAccept, "web:auto");
    checkRow(i18n::tr("webSharePage.requirePin"), !app_->webPin_.empty(), "web:pin");
    if (!app_->webPin_.empty()) {
        const std::string hint = i18n::format(i18n::tr("webSharePage.pinHint"), {{"pin", app_->webPin_}});
        putLabel({x, y, w, 20}, hint, 13, kRegular, p.warning);
        y += 22;
    }
    y += 12;

    if (download) {
        putLabel({x, y, w, 22}, i18n::tr("webSharePage.requests"), 13, kSemiBold, p.text);
        y += 28;
        if (app_->webPending_.empty()) {
            putLabel({x, y, w, 22}, i18n::tr("webSharePage.noRequests"), 13, kRegular, p.disabledText);
            y += 30;
        } else {
            for (int i = 0; i < int(app_->webPending_.size()); ++i) {
                const WebPendingRequest& request = app_->webPending_[std::size_t(i)];
                const RectF row{x, y, w, 56};
                rounded(row, 12, p.card);
                const RectF iconTile{row.x + 12, row.y + 12, 32, 32};
                rounded(iconTile, 9, p.alternate);
                putIcon({iconTile.x + 7, iconTile.y + 7, 18, 18}, "drop-device", p.secondaryText);
                putLabel({row.x + 54, row.y + 8, row.width - 54 - 200, 20}, request.ip, 13, kMedium, p.text);
                putLabel({row.x + 54, row.y + 28, row.width - 54 - 200, 18}, request.userAgent, 11.5, kRegular,
                         p.disabledText);
                const RectF declineRect{row.x + row.width - 188, row.y + 12, 84, 32};
                rounded(declineRect, 16, hovered("web:decline", i) ? p.tileHover : p.alternate);
                putLabel({declineRect.x, declineRect.y, declineRect.width, declineRect.height}, i18n::tr("general.decline"),
                         12.5, kMedium, p.text, 1);
                addHit("web:decline", declineRect, i);
                const RectF acceptRect{row.x + row.width - 96, row.y + 12, 84, 32};
                rounded(acceptRect, 16, hovered("web:accept", i) ? mix(p.accent, Color::rgb(0xFFFFFF), 0.12) : p.accent);
                putLabel({acceptRect.x, acceptRect.y, acceptRect.width, acceptRect.height}, i18n::tr("general.accept"), 12.5,
                         kSemiBold, Color::rgb(0xFFFFFF), 1);
                addHit("web:accept", acceptRect, i);
                y += 56 + 8;
            }
        }
    }
    contentHeight_ = y + 40 + app_->scroll_;
}

void RootView::buildHistory()
{
    const Palette p = palette();
    clipTop_ = app_->scroll_ > 0.5 ? 48.0 : 0;
    const double x = pushedLeft() + 15;
    const double w = std::max(100.0, pushedWidth() - 30);
    double y = 48 + 30 - app_->scroll_;
    const Color white = Color::rgb(0xFFFFFF);

    historyCache_ = app_->settings_.history;
    auto pillButton = [&](const RectF& rect, const std::string& id, const std::string& label,
                          const std::string& glyph, bool enabled) {
        const bool hov = enabled && hovered(id);
        Color bg = enabled ? (hov ? mix(p.accent, white, 0.10) : p.accent) : p.accent.withAlpha(0.38);
        rounded(rect, rect.height / 2, bg);
        const Color fg = white.withAlpha(enabled ? 1.0 : 0.8);
        putIcon({rect.x + 16, rect.y + (rect.height - 16) / 2, 16, 16}, glyph, fg);
        putLabel({rect.x + 16 + 16 + 8, rect.y, rect.width - 16 - 16 - 8 - 10, rect.height}, label, 13,
                 kMedium, fg);
        if (enabled)
            addHit(id, rect);
    };
    const double bh = 36;
    const std::string folderLabel = i18n::tr("receiveHistoryPage.openFolder");
    const double folderW = 16 + 16 + 8 + textWidth(folderLabel, 13, kMedium) + 16 + 10;
    pillButton({x, y, folderW, bh}, "hist:folder", folderLabel, "folder", true);
    const std::string clearLabel = i18n::tr("receiveHistoryPage.deleteHistory");
    const double clearW = 16 + 16 + 8 + textWidth(clearLabel, 13, kMedium) + 16 + 10;
    pillButton({x + folderW + 16, y, clearW, bh}, "hist:clear", clearLabel, "drop-trash", !historyCache_.empty());
    y += bh + 20;

    if (historyCache_.empty()) {
        putLabel({x - 15, y + 100, w + 30, 30}, i18n::tr("receiveHistoryPage.empty"), 21, kBold, p.text, 1);
        y += 100 + 34;
    } else {
        for (int i = 0; i < int(historyCache_.size()); ++i) {
            const HistoryEntry& entry = historyCache_[std::size_t(i)];
            const double top = y + 8;
            const RectF row{x, top, w, 50};
            const RectF thumb{x, top, 50, 50};
            rounded(thumb, 10, p.alternate);
            putIcon({thumb.x + 9, thumb.y + 9, 32, 32},
                    entry.isMessage ? std::string("drop-message") : fileTypeGlyph(entry.fileType),
                    entry.isMessage ? p.accent : p.secondaryText);
            const double textX = x + 50 + 10;
            const double textW = std::max(40.0, w - 60 - 10 - 32);
            putLabel({textX, top + 5, textW, 22},
                     entry.fileName.empty() ? std::string("-") : entry.fileName, 16, kRegular, p.text, 0, false,
                     true, true, 1);
            const std::string sender = entry.senderAlias.empty() ? std::string("Drop") : entry.senderAlias;
            const std::string meta = formatTimestamp(entry.timestamp) + " - " + formatSize(entry.fileSize) + " - "
                + sender;
            putLabel({textX, top + 26, textW, 18}, meta, 13, kRegular, p.disabledText, 0, false, true, true, 1);
            addHit("hist:open", row, i);
            const RectF menuRect{x + w - 32, top + 9, 32, 32};
            if (hovered("hist:menu", i))
                rounded(menuRect, 16, p.tileHover);
            putIcon({menuRect.x + 8, menuRect.y + 8, 16, 16}, "drop-more", p.text.withAlpha(0.75));
            addHit("hist:menu", menuRect, i);
            y += 50 + 16;
        }
    }
    contentHeight_ = y + 26 + app_->scroll_;
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void RootView::paint(Painter& painter)
{
    for (const Op& op : ops_) {
        switch (op.shape) {
        case Shape::Rect:
            painter.fillRect(op.rect, op.color);
            break;
        case Shape::Rounded:
            if (op.color.a > 0)
                painter.fillRoundedRect(op.rect, op.radius, op.color);
            if (op.color2.a > 0 && op.width > 0)
                painter.strokeRoundedRect(op.rect, op.radius, op.color2, std::max(1, painter.borderWidth(op.width)));
            break;
        case Shape::Ellipse:
            painter.fillEllipse(op.rect, op.color);
            break;
        case Shape::Line:
            painter.drawLine({op.rect.x, op.rect.y}, {op.rect.width, op.rect.height}, op.color, op.width);
            break;
        case Shape::OrbitMark:
            drawOrbitMark(painter, op.rect, op.color);
            break;
        case Shape::SpinOrbit:
            drawOrbitMark(painter, op.rect, op.color, receiveDeg_);
            break;
        case Shape::Spinner:
            drawSpinner(painter, op.rect, op.color, spinnerDeg_);
            break;
        case Shape::SpinRefresh:
            drawRefreshGlyph(painter, op.rect, op.color, scanDeg_);
            break;
        case Shape::Progress: {
            painter.fillRoundedRect(op.rect, op.radius, op.color);
            if (op.value > 0) {
                const double fillWidth = std::max(op.rect.height, op.rect.width * op.value);
                painter.fillRoundedRect({op.rect.x, op.rect.y, std::min(fillWidth, op.rect.width), op.rect.height},
                                        op.radius, op.color2);
            }
            break;
        }
        }
    }
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

const RootView::Hit* RootView::hitAt(PointF point) const
{
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (isPushedPage() && it->id != "pushed:back" && it->rect.y < 47.5)
            continue;
        if (!isPushedPage() && app_ && app_->overlay_ == Overlay::None && app_->scroll_ > 0.5
            && it->rect.y < viewTop_ - 0.5)
            continue;
        if (it->rect.contains(point))
            return &*it;
    }
    return nullptr;
}

void RootView::pointerPress(const PointerEvent& event)
{
    if (!app_ || event.button != MouseButton::Left)
        return;
    if (const Hit* hit = hitAt(event.position)) {
        // The hit vector can be rebuilt by the action; copy it first.
        const Hit copy = *hit;
        activate(copy);
        return;
    }
    // The title bar moves the window and a double click maximizes it, as the
    // toolkit's WindowHeader does over its own controls.
    const RectF bounds = localRect();
    const double sidebarW = std::min(metrics::sidebarWidth, bounds.width);
    bool onTitleBar = false;
    if (isPushedPage()) {
        onTitleBar = event.position.y < 48;
    } else {
        const bool onSidebarBar = event.position.x < sidebarW && event.position.y < metrics::headerHeight;
        const bool onPageHeader = event.position.x >= sidebarW && event.position.x < bounds.width &&
                                  event.position.y < std::max(0.0, viewTop_ - 8);
        onTitleBar = onSidebarBar || onPageHeader;
    }
    if (onTitleBar) {
        if (event.clickCount >= 2) {
            if (header_)
                header_->toggleMaximized();
        } else if (Window* w = window()) {
            w->startMove();
        }
    }
}

void RootView::pointerMove(const PointerEvent& event)
{
    if (!app_)
        return;
    const Hit* hit = hitAt(event.position);
    const std::string newId = hit ? hit->id : std::string();
    const int newIndex = hit ? hit->index : -1;
    if (newId == hoverId_ && newIndex == hoverIndex_)
        return;
    hoverId_ = newId;
    hoverIndex_ = newIndex;
    refreshAll();
}

void RootView::pointerRelease(const PointerEvent&)
{
    pressId_.clear();
    pressIndex_ = -1;
}

void RootView::pointerLeave()
{
    if (hoverId_.empty())
        return;
    hoverId_.clear();
    hoverIndex_ = -1;
    refreshAll();
}

bool RootView::scroll(const ScrollEvent& event)
{
    if (!app_ || maxScroll_ <= 0)
        return false;
    if (!scroller_) {
        if (!window())
            return false;
        scroller_ = std::make_unique<Scroller>(window(), this);
        scroller_->setElastic(false);
    }
    return scroller_->handleScroll(event);
}

bool RootView::keyPress(const KeyEvent& event)
{
    if (!app_)
        return false;
    if (event.key == key::Escape) {
        app_->goBack();
        return true;
    }
    return false;
}

bool RootView::canDrop(const DropOffer& offer) const
{
    return app_ && app_->canAcceptDrop() && offer.hasMimeType("text/uri-list");
}

void RootView::dragEnter(const DragEvent&)
{
    if (!app_)
        return;
    app_->dropActive_ = true;
    refreshAll();
}

uint32_t RootView::dragUpdate(const DragEvent&)
{
    return CopyAction;
}

void RootView::dragLeave()
{
    if (!app_)
        return;
    app_->dropActive_ = false;
    refreshAll();
}

uint32_t RootView::drop(const DragEvent& event)
{
    if (!app_)
        return NoAction;
    app_->dropActive_ = false;
    if (event.offer && event.offer->hasMimeType("text/uri-list")) {
        event.offer->read("text/uri-list", [this](std::string data) {
            std::vector<std::string> uris;
            std::size_t start = 0;
            while (start <= data.size()) {
                std::size_t end = data.find_first_of("\r\n", start);
                std::string entry = trim(data.substr(start, end == std::string::npos ? std::string::npos : end - start));
                if (!entry.empty() && entry.front() != '#')
                    uris.push_back(entry);
                if (end == std::string::npos)
                    break;
                start = data.find_first_not_of("\r\n", end);
                if (start == std::string::npos)
                    break;
            }
            if (!uris.empty())
                app_->dropUris(uris);
        });
    }
    refreshAll();
    return CopyAction;
}

void RootView::openMenu(std::unique_ptr<Menu> menu, PointF at)
{
    if (!menu || !window())
        return;
    popupMenu_ = std::move(menu);
    popupMenu_->setDropDown(true);
    popupMenu_->popupAt(window(), at);
}

void RootView::activate(const Hit& hit)
{
    const std::string& id = hit.id;
    const int index = hit.index;
    const Settings& s = app_->settings_;
    const PointF menuAt{hit.rect.x, hit.rect.bottom() + 4};

    if (id == "nav:receive") {
        app_->setPage(Page::Receive);
    } else if (id == "nav:send") {
        app_->setPage(Page::Send);
    } else if (id == "nav:settings") {
        app_->setPage(Page::Settings);
    } else if (id == "recv:history") {
        app_->openOverlay(Overlay::History);
    } else if (id == "recv:info") {
        showAdvanced_ = !showAdvanced_;
        refreshAll();
    } else if (id == "recv:link") {
        app_->openWebShare(false);
    } else if (id == "pushed:back") {
        app_->goBack();
    } else if (id == "send:pick" || id == "send:files") {
        app_->pickFiles();
    } else if (id == "send:folder") {
        app_->pickFolder();
    } else if (id == "send:text") {
        app_->promptMessage();
    } else if (id == "send:paste") {
        app_->pasteClipboard();
    } else if (id == "send:clear") {
        app_->clearSelection();
    } else if (id == "send:remove") {
        app_->removeSelection(std::size_t(index));
    } else if (id == "send:mode") {
        app_->setSendMode(index);
    } else if (id == "send:scan") {
        app_->startScan();
    } else if (id == "send:device") {
        if (index >= 0 && index < int(devicesCache_.size()))
            app_->onDeviceClicked(devicesCache_[std::size_t(index)].fingerprint);
    } else if (id == "send:fav") {
        if (index >= 0 && index < int(devicesCache_.size()))
            app_->toggleFavorite(devicesCache_[std::size_t(index)].fingerprint);
    } else if (id == "send:multi") {
        app_->sendSelectedTargets();
    } else if (id == "send:manual") {
        app_->promptManualSend();
    } else if (id == "set:theme") {
        auto menu = std::make_unique<Menu>();
        const char* modes[] = {"system", "light", "dark"};
        for (int i = 0; i < 3; ++i) {
            const std::string mode = modes[i];
            const size_t item = menu->addItem(i18n::tr("settingsTab.general.brightnessOptions." + mode),
                                            [this, mode] { app_->setThemeMode(mode); });
            if (s.theme == mode)
                menu->setItemChecked(item, true);
        }
        openMenu(std::move(menu), menuAt);
    } else if (id == "set:color") {
        auto menu = std::make_unique<Menu>();
        const std::pair<const char*, std::string> modes[] = {
            {"system", i18n::tr("settingsTab.general.colorOptions.system")},
            {"drop", "Drop"},
            {"oled", i18n::tr("settingsTab.general.colorOptions.oled")},
        };
        for (const auto& [mode, label] : modes) {
            const std::string value = mode;
            const size_t item = menu->addItem(label, [this, value] { app_->setColorMode(value); });
            if (s.colorMode == value)
                menu->setItemChecked(item, true);
        }
        openMenu(std::move(menu), menuAt);
    } else if (id == "set:lang") {
        auto menu = std::make_unique<Menu>();
        const std::string current = i18n::locale() == "en" ? std::string("en") : i18n::locale();
        size_t item = menu->addItem(i18n::tr("settingsTab.general.languageOptions.system"),
                                    [this] { app_->setLocale("system"); });
        if (s.locale.empty())
            menu->setItemChecked(item, true);
        for (const std::string& locale : i18n::availableLocales()) {
            std::string name = cutefish::base::Locale::languageName(locale, current);
            if (name.empty())
                name = locale;
            item = menu->addItem(name, [this, locale] { app_->setLocale(locale); });
            if (s.locale == locale)
                menu->setItemChecked(item, true);
        }
        openMenu(std::move(menu), menuAt);
    } else if (id == "set:tray") {
        app_->toggleSetting(6);
    } else if (id == "set:autostart") {
        app_->toggleAutoStart();
    } else if (id == "set:autostarthidden") {
        app_->setAutoStartHidden(!s.autoStartLaunchHidden);
    } else if (id == "set:software") {
        app_->toggleSetting(10);
    } else if (id == "set:animations") {
        app_->toggleSetting(7);
    } else if (id == "set:quicksave") {
        app_->setQuickSave(s.quickSave == QuickSaveMode::On ? QuickSaveMode::Off : QuickSaveMode::On);
    } else if (id == "set:quickfav") {
        app_->setQuickSave(s.quickSave == QuickSaveMode::Favorites ? QuickSaveMode::Off : QuickSaveMode::Favorites);
    } else if (id == "set:pin") {
        app_->promptReceivePin();
    } else if (id == "set:destination") {
        if (s.destinationDir.empty())
            app_->pickDestination();
        else
            app_->resetDestination();
    } else if (id == "set:autofinish") {
        app_->toggleSetting(8);
    } else if (id == "set:history") {
        app_->toggleSetting(1);
    } else if (id == "set:verify") {
        app_->toggleSetting(0);
    } else if (id == "set:sendlauto") {
        app_->toggleSetting(3);
    } else if (id == "set:checksums") {
        app_->toggleSetting(4);
    } else if (id == "set:serverstart") {
        app_->startServices();
    } else if (id == "set:serverrestart") {
        app_->restartServices();
        app_->toast(i18n::tr("general.restart"));
    } else if (id == "set:serverstop") {
        app_->stopServices();
    } else if (id == "set:alias") {
        app_->promptAlias();
    } else if (id == "set:deviceType") {
        auto menu = std::make_unique<Menu>();
        const std::pair<const char*, std::pair<const char*, const char*>> types[] = {
            {"mobile", {"Mobile", "drop-device-mobile"}},
            {"desktop", {"Desktop", "drop-device-desktop"}},
            {"web", {"Web", "drop-globe"}},
            {"headless", {"Headless", "drop-device-headless"}},
            {"server", {"Server", "drop-device-server"}},
        };
        for (const auto& [type, info] : types) {
            const std::string value = type;
            const size_t item = menu->addItem(info.first, [this, value] { app_->setDeviceType(value); });
            menu->setItemGlyph(item, info.second);
            if (s.deviceType == value)
                menu->setItemChecked(item, true);
        }
        openMenu(std::move(menu), menuAt);
    } else if (id == "set:network") {
        auto menu = std::make_unique<Menu>();
        size_t item = menu->addItem(i18n::tr("settingsTab.network.networkOptions.all"),
                                    [this] { app_->setNetworkWhitelist(std::string()); });
        if (s.networkWhitelist.empty())
            menu->setItemChecked(item, true);
        for (const std::string& address : localAddresses()) {
            item = menu->addItem(address, [this, address] { app_->setNetworkWhitelist(address); });
            if (!s.networkWhitelist.empty() && s.networkWhitelist.front() == address)
                menu->setItemChecked(item, true);
        }
        openMenu(std::move(menu), menuAt);
    } else if (id == "set:https") {
        app_->toggleHttpsSetting();
    } else if (id == "set:about") {
        app_->showAbout();
    } else if (id == "set:donate") {
        app_->openDonation();
    } else if (id == "set:privacy") {
        app_->openPrivacy();
    } else if (id == "set:changelog") {
        app_->openChangelog();
    } else if (id == "set:advanced") {
        app_->setAdvancedSettings(!s.advancedSettings);
    } else if (id == "req:accept") {
        app_->acceptReceive(true);
    } else if (id == "req:decline") {
        app_->declineReceive();
    } else if (id == "req:close") {
        app_->closeReceive();
    } else if (id == "req:copy") {
        app_->copyToClipboard(app_->receive_.message, i18n::tr("general.copiedToClipboard"));
    } else if (id == "req:openlink") {
        app_->openUri(trim(app_->receive_.message));
    } else if (id == "recvprog:cancel") {
        app_->cancelReceive();
    } else if (id == "recvprog:done") {
        app_->closeReceive();
    } else if (id == "recvprog:open") {
        app_->openReceiveResult();
    } else if (id == "sendprog:cancel") {
        app_->cancelSend(app_->activeSendId_);
    } else if (id == "sendprog:done") {
        app_->closeSendProgress();
    } else if (id == "web:copy") {
        if (index >= 0 && index < int(webUrlsCache_.size()))
            app_->copyToClipboard(webUrlsCache_[std::size_t(index)], i18n::tr("general.copiedToClipboard"));
    } else if (id == "web:qr") {
        if (index >= 0 && index < int(webUrlsCache_.size()))
            app_->showQrDialog(webUrlsCache_[std::size_t(index)]);
    } else if (id == "web:tv") {
        if (index >= 0 && index < int(webUrlsCache_.size()))
            app_->showUrlZoom(webUrlsCache_[std::size_t(index)]);
    } else if (id == "web:open") {
        if (index >= 0 && index < int(webUrlsCache_.size()))
            app_->openUri(webUrlsCache_[std::size_t(index)]);
    } else if (id == "web:enc") {
        app_->setWebEncryption(!app_->webHttps_);
    } else if (id == "web:pin") {
        app_->promptWebPin();
    } else if (id == "web:auto") {
        const bool download = app_->overlay_ == Overlay::WebShare;
        const bool current = download ? s.shareViaLinkAutoAccept : s.receiveViaLinkAutoAccept;
        app_->setWebAutoAccept(!current);
    } else if (id == "web:accept") {
        if (index >= 0 && index < int(app_->webPending_.size()))
            app_->acceptWebPending(app_->webPending_[std::size_t(index)].sessionId, true);
    } else if (id == "web:decline") {
        if (index >= 0 && index < int(app_->webPending_.size()))
            app_->acceptWebPending(app_->webPending_[std::size_t(index)].sessionId, false);
    } else if (id == "web:back") {
        app_->closeWeb();
    } else if (id == "hist:folder") {
        app_->openPath(s.destination());
    } else if (id == "hist:clear") {
        app_->confirmClearHistory();
    } else if (id == "hist:open") {
        if (index >= 0 && index < int(s.history.size()))
            app_->openHistoryEntry(std::size_t(index));
    } else if (id == "hist:menu") {
        if (index >= 0 && index < int(s.history.size())) {
            const HistoryEntry& entry = s.history[std::size_t(index)];
            auto menu = std::make_unique<Menu>();
            if (!entry.path.empty()) {
                menu->addItem(i18n::tr("receiveHistoryPage.entryActions.open"),
                              [this, index] { app_->openHistoryEntry(std::size_t(index)); });
                menu->addItem(i18n::tr("receiveHistoryPage.entryActions.showInFolder"),
                              [this, index] { app_->openHistoryInFolder(std::size_t(index)); });
            }
            menu->addItem(i18n::tr("receiveHistoryPage.entryActions.info"),
                          [this, index] { app_->showHistoryInfo(std::size_t(index)); });
            menu->addSeparator();
            menu->addItem(i18n::tr("receiveHistoryPage.entryActions.deleteFromHistory"),
                          [this, index] { app_->deleteHistoryEntry(std::size_t(index)); });
            openMenu(std::move(menu), menuAt);
        }
    }
}

} // namespace drop

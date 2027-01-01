// The single custom-painted view that draws the whole Drop window.
#pragma once

#include "drop_app.h"
#include "theme.h"
#include "ui/color_mixer.h"
#include "ui/drag.h"
#include "ui/geometry.h"
#include "ui/painter.h"
#include "ui/scroller.h"
#include "ui/view.h"

#include <memory>
#include <string>
#include <vector>

namespace cutefish::ui {
class Icon;
class Label;
class Menu;
class WindowHeader;
}

namespace drop {

class RootView final : public cutefish::ui::View, public cutefish::ui::Scroller::Target
{
public:
    explicit RootView(DropApp* app);
    ~RootView() override;

    // Re-runs layout (which rebuilds all labels, icons and hit regions).
    void refreshAll();
    void refreshPaintOnly();
    void syncSettingsFields();
    void setSpinAngles(double receiveDeg, double scanDeg, double spinnerDeg);
    void stopScrolling();
    void resetInfoPanel();
    cutefish::ui::WindowHeader* header() const { return header_; }

    // Scroller::Target
    cutefish::ui::Scroller::Axis horizontalAxis() const override;
    cutefish::ui::Scroller::Axis verticalAxis() const override;
    cutefish::ui::PointF position() const override;
    void applyPosition(cutefish::ui::PointF position) override;

protected:
    void layout() override;
    void paint(cutefish::ui::Painter& painter) override;
    bool acceptsPointer() const override { return true; }
    bool acceptsFocus() const override { return true; }
    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void pointerMove(const cutefish::ui::PointerEvent& event) override;
    void pointerRelease(const cutefish::ui::PointerEvent& event) override;
    void pointerLeave() override;
    bool scroll(const cutefish::ui::ScrollEvent& event) override;
    bool keyPress(const cutefish::ui::KeyEvent& event) override;
    bool canDrop(const cutefish::ui::DropOffer& offer) const override;
    void dragEnter(const cutefish::ui::DragEvent& event) override;
    uint32_t dragUpdate(const cutefish::ui::DragEvent& event) override;
    void dragLeave() override;
    uint32_t drop(const cutefish::ui::DragEvent& event) override;

private:
    enum class Shape {
        Rect,
        Rounded,
        Ellipse,
        Line,
        OrbitMark,
        Progress,
        SpinOrbit,
        Spinner,
        SpinRefresh,
    };

    struct Op
    {
        Shape shape = Shape::Rect;
        RectF rect;
        double radius = 0;
        cutefish::ui::Color color;
        cutefish::ui::Color color2;
        double width = 0;
        double value = 0;
    };

    struct Hit
    {
        std::string id;
        RectF rect;
        int index = -1;
    };

    // Shape and child-pool builders used by rebuild().
    void fillRect(const RectF& rect, cutefish::ui::Color color);
    void rounded(const RectF& rect, double radius, cutefish::ui::Color fill, cutefish::ui::Color border = {},
                 double borderWidth = 0);
    void ellipse(const RectF& rect, cutefish::ui::Color color);
    void line(cutefish::ui::PointF from, cutefish::ui::PointF to, cutefish::ui::Color color, double width);
    void progressBar(const RectF& rect, double value, cutefish::ui::Color track, cutefish::ui::Color fill);
    void orbitMark(const RectF& rect, cutefish::ui::Color color);
    void spinOrbitMark(const RectF& rect, cutefish::ui::Color color);
    void spinner(const RectF& rect, cutefish::ui::Color color);
    void spinRefresh(const RectF& rect, cutefish::ui::Color color);
    void checkbox(const RectF& box, bool checked);
    void switchControl(const RectF& track, bool on);
    void putLabel(const RectF& rect, const std::string& text, double fontSize, int weight,
                  cutefish::ui::Color color, int align = 0, bool wrap = false, bool elide = true,
                  bool vcenter = true, int maxLines = 1);
    void putIcon(const RectF& rect, const std::string& glyph, cutefish::ui::Color color);
    double textWidth(const std::string& text, double fontSize, int weight);
    void buildReceiveTools(const Palette& p, bool content);
    void addHit(const std::string& id, const RectF& rect, int index = -1);
    void clearChildren();
    bool hovered(const std::string& id, int index = -1) const;
    bool pressed(const std::string& id, int index = -1) const;

    void rebuild();
    void buildSidebar();
    void buildReceivePage();
    void buildSendPage();
    void buildSettingsPage();
    void buildReceiveRequest();
    void buildReceiveProgress();
    void buildSendProgress();
    void buildWebPage();
    void buildHistory();
    void buildHeader(const std::string& title, const std::string& subtitle);
    void drawPushedHeader(const Palette& p, const std::string& title);
    void drawScrollbar(const Palette& p, double top, double bottom);

    // Shared geometry.
    double mainLeft() const { return metrics::sidebarWidth; }
    RectF mainArea() const;
    double columnLeft() const;
    double columnWidth() const;
    double viewTop() const { return viewTop_; }
    double viewBottom() const;
    bool isPushedPage() const;
    double pushedLeft() const;
    double pushedWidth() const;

    void activate(const Hit& hit);
    void openMenu(std::unique_ptr<cutefish::ui::Menu> menu, cutefish::ui::PointF at);
    const Hit* hitAt(cutefish::ui::PointF point) const;
    void syncViewport();

    DropApp* app_ = nullptr;
    cutefish::ui::WindowHeader* header_ = nullptr;
    cutefish::ui::Label* measureLabel_ = nullptr;

    std::vector<cutefish::ui::Label*> labelPool_;
    std::vector<cutefish::ui::Icon*> iconPool_;
    std::size_t labelCursor_ = 0;
    std::size_t iconCursor_ = 0;

    std::vector<Op> ops_;
    std::vector<Hit> hits_;
    std::vector<Device> devicesCache_;
    std::vector<std::string> webUrlsCache_;
    std::vector<HistoryEntry> historyCache_;
    std::vector<RectF> historyMenuRects_;

    std::string hoverId_;
    int hoverIndex_ = -1;
    std::string pressId_;
    int pressIndex_ = -1;

    std::unique_ptr<cutefish::ui::Scroller> scroller_;
    std::unique_ptr<cutefish::ui::Menu> popupMenu_;
    double receiveDeg_ = 0;
    double scanDeg_ = 0;
    double spinnerDeg_ = 0;

    double viewTop_ = 82; // Top of the scrolling content, set by buildHeader.
    double contentHeight_ = 0;
    double maxScroll_ = 0;
    double clipTop_ = 0; // When scrolling, content labels and icons above this are dropped.
    bool showAdvanced_ = false;
};

} // namespace drop

#include "icons.h"

#include "ui/icon.h"
#include "ui/path.h"

#include <cmath>

namespace drop {

using namespace cutefish::ui;

namespace {

const Glyph kGlyphs[] = {
    {"drop-plane",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M2.01 21L23 12 2.01 3 2 10l15 2-15 2z"/></svg>)"},
    {"drop-globe",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M11.99 2C6.47 2 2 6.48 2 12s4.47 10 9.99 10C17.52 22 22 17.52 22 12S17.52 2 11.99 2zm6.93 6h-2.95c-.32-1.25-.78-2.45-1.38-3.56 1.84.63 3.37 1.91 4.33 3.56zM12 4.04c.83 1.2 1.48 2.53 1.91 3.96h-3.82c.43-1.43 1.08-2.76 1.91-3.96zM4.26 14C4.1 13.36 4 12.69 4 12s.1-1.36.26-2h3.38c-.08.66-.14 1.32-.14 2 0 .68.06 1.34.14 2H4.26zm.82 2h2.95c.32 1.25.78 2.45 1.38 3.56-1.84-.63-3.37-1.9-4.33-3.56zm2.95-8H5.08c.96-1.66 2.49-2.93 4.33-3.56C8.81 5.55 8.35 6.75 8.03 8zM12 19.96c-.83-1.2-1.48-2.53-1.91-3.96h3.82c-.43 1.43-1.08 2.76-1.91 3.96zM14.34 14H9.66c-.09-.66-.16-1.32-.16-2 0-.68.07-1.35.16-2h4.68c.09.65.16 1.32.16 2 0 .68-.07 1.34-.16 2zm.25 5.56c.6-1.11 1.06-2.31 1.38-3.56h2.95c-.96 1.65-2.49 2.93-4.33 3.56zM16.36 14c.08-.66.14-1.32.14-2 0-.68-.06-1.34-.14-2h3.38c.16.64.26 1.31.26 2s-.1 1.36-.26 2h-3.38z"/></svg>)"},
    {"drop-settings",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M19.14 12.94a7.4 7.4 0 0 0 0-1.88l2.03-1.58a.5.5 0 0 0 .12-.64l-1.92-3.32a.5.5 0 0 0-.61-.22l-2.39.96a7.3 7.3 0 0 0-1.62-.94l-.36-2.54a.5.5 0 0 0-.5-.42h-3.84a.5.5 0 0 0-.5.42l-.36 2.54c-.58.24-1.12.55-1.62.94l-2.39-.96a.5.5 0 0 0-.61.22L2.71 8.84a.5.5 0 0 0 .12.64l2.03 1.58a7.4 7.4 0 0 0 0 1.88l-2.03 1.58a.5.5 0 0 0-.12.64l1.92 3.32c.13.22.39.31.61.22l2.39-.96c.5.39 1.04.7 1.62.94l.36 2.54c.04.24.25.42.5.42h3.84c.25 0 .46-.18.5-.42l.36-2.54c.58-.24 1.12-.55 1.62-.94l2.39.96c.22.09.48 0 .61-.22l1.92-3.32a.5.5 0 0 0-.12-.64l-2.03-1.58zM12 15.5a3.5 3.5 0 1 1 0-7 3.5 3.5 0 0 1 0 7z"/></svg>)"},
    {"drop-history",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M3.5 12a8.5 8.5 0 1 0 2.6-6.1M3.5 4.5V9h4.5M12 7.5V12l3 2" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg>)"},
    {"drop-text",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M5 6h14M5 11h14M5 16h9" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>)"},
    {"drop-file",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M6 2.5h7L17.5 7v14.5H6zM13 2.5V7h4.5" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round"/></svg>)"},
    {"drop-video",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><rect x="3" y="5" width="18" height="14" rx="2" stroke="currentColor" stroke-width="1.8"/><path d="M8 5v14M16 5v14" stroke="currentColor" stroke-width="1.8"/></svg>)"},
    {"drop-pdf",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M6 2.5h7L17.5 7v14.5H6zM13 2.5V7h4.5M8.5 12.5h7M8.5 16h7" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round"/></svg>)"},
    {"drop-app",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><rect x="4" y="4" width="6.5" height="6.5" rx="1.5" stroke="currentColor" stroke-width="1.8"/><rect x="13.5" y="4" width="6.5" height="6.5" rx="1.5" stroke="currentColor" stroke-width="1.8"/><rect x="4" y="13.5" width="6.5" height="6.5" rx="1.5" stroke="currentColor" stroke-width="1.8"/><rect x="13.5" y="13.5" width="6.5" height="6.5" rx="1.5" stroke="currentColor" stroke-width="1.8"/></svg>)"},
    {"drop-star",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M12 3.2l2.7 5.5 6.1.9-4.4 4.3 1 6.1L12 17.1 6.6 20l1-6.1L3.2 9.6l6.1-.9z" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round"/></svg>)"},
    {"drop-star-filled",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M12 3.2l2.7 5.5 6.1.9-4.4 4.3 1 6.1L12 17.1 6.6 20l1-6.1L3.2 9.6l6.1-.9z"/></svg>)"},
    {"drop-copy",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><rect x="9" y="9" width="11" height="11" rx="2" stroke="currentColor" stroke-width="1.8"/><path d="M5 15V6a2 2 0 0 1 2-2h9" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>)"},
    {"drop-trash",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M4 6h16M9 6V4h6v2M6.5 6l1 14h9l1-14M10 10v6M14 10v6" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>)"},
    {"drop-add",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M12 5v14M5 12h14" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>)"},
    {"drop-back",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M15 5l-7 7 7 7" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg>)"},
    {"drop-external",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M13 5h6v6M19 5l-8 8M18 14v4a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>)"},
    {"drop-device",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><rect x="3" y="5" width="18" height="11" rx="2" stroke="currentColor" stroke-width="1.8"/><path d="M8 20h8M12 16v4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>)"},
    {"drop-message",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M4 5h16v11H9.5L4 20z" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round"/></svg>)"},
    {"drop-wifi",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M1 9l2 2c4.97-4.97 13.03-4.97 18 0l2-2C16.93 2.93 7.08 2.93 1 9zm8 8l3 3 3-3c-1.65-1.66-4.34-1.66-6 0zm-4-4l2 2c2.76-2.76 7.24-2.76 10 0l2-2C15.14 9.14 8.87 9.14 5 13z"/></svg>)"},
    {"drop-orbit",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><path d="M19.1 11.5A7.2 7.2 0 1 1 10.4 5.1" stroke="currentColor" stroke-width="2.4" stroke-linecap="round"/><circle cx="16.4" cy="6.8" r="1.9" fill="currentColor"/></svg>)"},
    {"drop-gear-small",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none"><circle cx="12" cy="12" r="3.2" stroke="currentColor" stroke-width="1.8"/><path d="M12 3v3M12 18v3M3 12h3M18 12h3M5.6 5.6l2.1 2.1M16.3 16.3l2.1 2.1M18.4 5.6l-2.1 2.1M7.7 16.3l-2.1 2.1" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>)"},
    {"drop-play",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M8 5v14l11-7z"/></svg>)"},
    {"drop-more",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><circle cx="12" cy="5" r="2"/><circle cx="12" cy="12" r="2"/><circle cx="12" cy="19" r="2"/></svg>)"},
    {"drop-qr",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="3" width="7" height="7" rx="1"/><rect x="14" y="3" width="7" height="7" rx="1"/><rect x="3" y="14" width="7" height="7" rx="1"/><path d="M14 14h2M18 14h3M14 17v1M14 20h2M18 18h3v3h-3z"/></svg>)"},
    {"drop-tv",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="2.5" y="4" width="19" height="13" rx="2"/><path d="M8 21h8M12 17v4"/></svg>)"},
    {"drop-device-desktop",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M20 3H4c-1.1 0-2 .9-2 2v11c0 1.1.9 2 2 2h6v2H7v2h10v-2h-3v-2h6c1.1 0 2-.9 2-2V5c0-1.1-.9-2-2-2zm0 13H4V5h16v11z"/></svg>)"},
    {"drop-device-mobile",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M17 1.01L7 1c-1.1 0-2 .9-2 2v18c0 1.1.9 2 2 2h10c1.1 0 2-.9 2-2V3c0-1.1-.9-1.99-2-1.99zM17 19H7V5h10v14z"/></svg>)"},
    {"drop-device-headless",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M20 4H4c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V6c0-1.1-.9-2-2-2zm0 14H4V8h16v10zm-2-1h-6v-2h6v2zM7.5 17l-1.41-1.41L8.67 13l-2.59-2.59L7.5 9l4 4-4 4z"/></svg>)"},
    {"drop-device-server",
     R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="currentColor"><path d="M20 13H4c-.55 0-1 .45-1 1v6c0 .55.45 1 1 1h16c.55 0 1-.45 1-1v-6c0-.55-.45-1-1-1zM7 19c-1.1 0-2-.9-2-2s.9-2 2-2 2 .9 2 2-.9 2-2 2zM20 3H4c-.55 0-1 .45-1 1v6c0 .55.45 1 1 1h16c.55 0 1-.45 1-1V4c0-.55-.45-1-1-1zM7 9c-1.1 0-2-.9-2-2s.9-2 2-2 2 .9 2 2-.9 2-2 2z"/></svg>)"},
};

void rotateAround(Painter& painter, PointF centre, double degrees)
{
    if (std::abs(degrees) > 0.001)
        painter.rotate(degrees, centre);
}

} // namespace

const Glyph* customGlyphs(size_t& count)
{
    count = sizeof(kGlyphs) / sizeof(kGlyphs[0]);
    return kGlyphs;
}

void registerGlyphs()
{
    size_t count = 0;
    const Glyph* glyphs = customGlyphs(count);
    for (size_t i = 0; i < count; ++i)
        cutefish::ui::Icon::registerGlyph(glyphs[i].name, glyphs[i].svg);
}

void drawOrbitMark(Painter& painter, const RectF& rect, Color color, double rotationDegrees)
{
    const double size = std::min(rect.width, rect.height);
    if (size <= 0)
        return;
    const double cx = rect.x + rect.width / 2;
    const double cy = rect.y + rect.height / 2;
    const double orbit = size * 0.30;
    painter.save();
    rotateAround(painter, {cx, cy}, rotationDegrees);
    cutefish::ui::Path ring;
    ring.arcTo({cx - orbit, cy - orbit, orbit * 2, orbit * 2}, -4.0, -270.0);
    painter.strokePath(ring, color, size * 0.105, cutefish::ui::LineCap::Round, cutefish::ui::LineJoin::Round);
    const double angle = -50.0 * M_PI / 180.0;
    const double dx = cx + std::cos(angle) * orbit;
    const double dy = cy + std::sin(angle) * orbit;
    const double dot = size * 0.075;
    painter.fillEllipse({dx - dot, dy - dot, dot * 2, dot * 2}, color);
    painter.restore();
}

void drawSpinner(Painter& painter, const RectF& rect, Color color, double rotationDegrees)
{
    const double size = std::min(rect.width, rect.height);
    if (size <= 0)
        return;
    const double cx = rect.x + rect.width / 2;
    const double cy = rect.y + rect.height / 2;
    const double radius = size * 0.38;
    painter.save();
    rotateAround(painter, {cx, cy}, rotationDegrees);
    cutefish::ui::Path arc;
    arc.arcTo({cx - radius, cy - radius, radius * 2, radius * 2}, -90.0, 255.0);
    painter.strokePath(arc, color, std::max(2.0, size * 0.105), cutefish::ui::LineCap::Round,
                       cutefish::ui::LineJoin::Round);
    painter.restore();
}

void drawRefreshGlyph(Painter& painter, const RectF& rect, Color color, double rotationDegrees)
{
    const double size = std::min(rect.width, rect.height);
    if (size <= 0)
        return;
    const double cx = rect.x + rect.width / 2;
    const double cy = rect.y + rect.height / 2;
    const double scale = size / 24.0;
    const double radius = 7.2 * scale;
    const double stroke = std::max(1.4, 2.0 * scale);
    const double arm = 4.2 * scale;
    painter.save();
    rotateAround(painter, {cx, cy}, rotationDegrees);
    auto arcWithArrow = [&](double startDeg, double sweepDeg) {
        cutefish::ui::Path arc;
        arc.arcTo({cx - radius, cy - radius, radius * 2, radius * 2}, startDeg, sweepDeg);
        painter.strokePath(arc, color, stroke, cutefish::ui::LineCap::Round, cutefish::ui::LineJoin::Round);
        const double end = (startDeg + sweepDeg) * M_PI / 180.0;
        const double ex = cx + std::cos(end) * radius;
        const double ey = cy + std::sin(end) * radius;
        const double tangent = end + M_PI / 2.0;
        const double tipX = ex + std::cos(tangent) * arm * 0.45;
        const double tipY = ey + std::sin(tangent) * arm * 0.45;
        for (double side : {-0.72, 0.72}) {
            const double angle = tangent + M_PI + side;
            painter.drawLine({tipX, tipY}, {tipX + std::cos(angle) * arm, tipY + std::sin(angle) * arm}, color,
                             stroke);
        }
    };
    arcWithArrow(-65.0, 135.0);
    arcWithArrow(115.0, 135.0);
    painter.restore();
}

} // namespace drop

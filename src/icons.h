// App glyphs and the round orbit-ring logo.
#pragma once

#include <cstddef>

#include "ui/geometry.h"
#include "ui/painter.h"

namespace drop {

using cutefish::ui::Color;
using cutefish::ui::Painter;
using cutefish::ui::RectF;

// Registers the app's own single-colour glyphs with the toolkit icon loader.
void registerGlyphs();

// An SVG glyph registered by registerGlyphs under a name.
struct Glyph
{
    const char* name;
    const char* svg;
};
const Glyph* customGlyphs(size_t& count);

// A small monochrome orbit mark, e.g. in the menu bar or on the Receive card.
void drawOrbitMark(Painter& painter, const RectF& rect, Color color, double rotationDegrees = 0);
// A rotating ring segment for loading indicators.
void drawSpinner(Painter& painter, const RectF& rect, Color color, double rotationDegrees = 0);
// Two circular arrows, turned by rotationDegrees (the scan button while searching).
void drawRefreshGlyph(Painter& painter, const RectF& rect, Color color, double rotationDegrees = 0);

} // namespace drop

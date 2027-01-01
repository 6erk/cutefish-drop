// Cutefish Drop — colours and metrics shared by every painted view.
#pragma once

#include <string>

#include "ui/geometry.h"
#include "ui/theme.h"

namespace drop {

using cutefish::ui::Color;

struct Palette
{
    Color windowBg;
    Color card;
    Color alternate;
    Color sidebar;
    Color text;
    Color secondaryText;
    Color disabledText;
    Color separator;
    Color tile;
    Color tileHover;
    Color rowHover;
    Color destructive;
    Color warning;
    Color accent;
    Color green;
    Color outline;
    Color inputBg;
    Color scrim;
};

// Colour mode chosen in Settings ("drop", "system" or "oled"), set by DropApp.
inline std::string gColorMode = "drop";

inline Palette palette()
{
    const cutefish::ui::Theme& theme = cutefish::ui::Theme::current();
    const bool dark = theme.darkMode;
    const bool oled = dark && gColorMode == "oled";
    Palette p;
    if (dark) {
        p.windowBg = oled ? Color::rgb(0x121213) : Color::rgb(0x262627);
        p.card = oled ? Color::rgb(0x232324) : Color::rgb(0x2C2C2D);
        p.alternate = oled ? Color::rgb(0x333334) : Color::rgb(0x3C3C3D);
        p.sidebar = oled ? Color::rgb(0x000000) : Color::rgb(0x1C1C1D);
        p.text = Color::rgb(0xFFFFFF);
        p.secondaryText = Color::rgb(0x888888);
        p.disabledText = Color::rgb(0x888888);
        p.separator = Color::rgb(0xFFFFFF).withAlpha(0.12);
        p.tile = Color::rgb(0xFFFFFF).withAlpha(oled ? 0.08 : 0.10);
        p.tileHover = Color::rgb(0xFFFFFF).withAlpha(0.16);
        p.rowHover = Color::rgb(0xFFFFFF).withAlpha(0.06);
        p.destructive = Color::rgb(0xFF453A);
        p.warning = Color::rgb(0xFEA042);
        p.green = Color::rgb(0x35BF56);
        p.outline = Color::rgb(0xFFFFFF).withAlpha(0.28);
        p.inputBg = Color::rgb(0xFFFFFF).withAlpha(0.07);
        p.scrim = Color::rgb(0x000000).withAlpha(0.45);
    } else {
        p.windowBg = Color::rgb(0xF5F6FA);
        p.card = Color::rgb(0xFFFFFF);
        p.alternate = Color::rgb(0xF2F4F5);
        p.sidebar = Color::rgb(0xE9EAEE);
        p.text = Color::rgb(0x323238);
        p.secondaryText = Color::rgb(0x64646E);
        p.disabledText = Color::rgb(0x64646E);
        p.separator = Color::rgb(0x000000).withAlpha(0.10);
        p.tile = Color::rgb(0x000000).withAlpha(0.05);
        p.tileHover = Color::rgb(0x000000).withAlpha(0.09);
        p.rowHover = Color::rgb(0x000000).withAlpha(0.04);
        p.destructive = Color::rgb(0xD92D20);
        p.warning = Color::rgb(0xB45600);
        p.green = Color::rgb(0x1F9D45);
        p.outline = Color::rgb(0x000000).withAlpha(0.22);
        p.inputBg = Color::rgb(0xFFFFFF);
        p.scrim = Color::rgb(0x000000).withAlpha(0.30);
    }
    // The desktop accent, blue by default in Cutefish.
    p.accent = theme.highlight.a > 0 ? theme.highlight : Color::rgb(0x1A76FF);
    return p;
}

// Metrics taken from the Flutter Cutefish theme.
namespace metrics {
inline constexpr double sidebarWidth = 228;
inline constexpr double headerHeight = 46;
inline constexpr double sidebarTileHeight = 58;
inline constexpr double cardRadius = 12;
inline constexpr double tileRadius = 12;
inline constexpr double contentMaxWidth = 620;
inline constexpr double pagePadding = 24;
} // namespace metrics

} // namespace drop

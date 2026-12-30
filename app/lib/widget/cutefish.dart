import 'dart:async';

import 'package:flutter/material.dart';
import 'package:localsend_app/config/theme.dart';
import 'package:localsend_app/gen/assets.gen.dart';
import 'package:localsend_app/util/native/platform_check.dart';
import 'package:window_manager/window_manager.dart';

/// A selected category tile's fill: the badge colour, darkened only as far as
/// the white text needs to read on it as large bold text (3:1).
Color cutefishSelectedFill(Color badge) {
  var fill = badge;
  for (var i = 0; i < 24 && _contrastRatio(Colors.white, fill) < 3.0; i++) {
    fill = fill.withValues(red: fill.r * 0.96, green: fill.g * 0.96, blue: fill.b * 0.96);
  }
  return fill;
}

double _contrastRatio(Color a, Color b) {
  final la = a.computeLuminance();
  final lb = b.computeLuminance();
  final lighter = la > lb ? la : lb;
  final darker = la > lb ? lb : la;
  return (lighter + 0.05) / (darker + 0.05);
}

/// The LocalSend mark on an accent rounded square, as the desktop draws app
/// marks beside window titles.
class CutefishAppMark extends StatelessWidget {
  final double size;

  const CutefishAppMark({this.size = 26, super.key});

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    return Container(
      width: size,
      height: size,
      decoration: BoxDecoration(
        color: cutefishSelectedFill(palette.highlight),
        borderRadius: BorderRadius.circular(size * 0.3),
      ),
      alignment: Alignment.center,
      child: Image.asset(
        Assets.img.logo32White.path,
        width: size * 0.68,
        height: size * 0.68,
        color: Colors.white,
        filterQuality: FilterQuality.medium,
      ),
    );
  }
}

class CutefishDestination {
  final String label;
  final IconData icon;

  const CutefishDestination({required this.label, required this.icon});
}

/// Lets the user move the window by dragging an empty header area, and
/// maximize or restore it with a double click, as a title bar does.
class CutefishWindowDragRegion extends StatelessWidget {
  final Widget child;

  const CutefishWindowDragRegion({required this.child, super.key});

  static bool get supported => checkPlatform([TargetPlatform.linux, TargetPlatform.macOS, TargetPlatform.windows]);

  @override
  Widget build(BuildContext context) {
    if (!supported) {
      return child;
    }
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onPanStart: (_) async {
        try {
          await windowManager.startDragging();
        } catch (_) {}
      },
      onDoubleTap: () async {
        try {
          if (await windowManager.isMaximized()) {
            await windowManager.unmaximize();
          } else {
            await windowManager.maximize();
          }
        } catch (_) {}
      },
      child: child,
    );
  }
}

/// The Cutefish window buttons (close, minimize, maximize or restore) as the
/// desktop's toolkit draws them: round glass plates, 22 px, 6 px apart, in the
/// top left corner of the window.
class CutefishWindowControls extends StatefulWidget {
  const CutefishWindowControls({super.key});

  @override
  State<CutefishWindowControls> createState() => _CutefishWindowControlsState();
}

class _CutefishWindowControlsState extends State<CutefishWindowControls> with WindowListener {
  bool _maximized = false;
  bool _active = true;
  int _hovered = -1;
  int _pressed = -1;

  @override
  void initState() {
    super.initState();
    if (CutefishWindowDragRegion.supported) {
      windowManager.addListener(this);
      unawaited(_sync());
    }
  }

  Future<void> _sync() async {
    try {
      final maximized = await windowManager.isMaximized();
      final focused = await windowManager.isFocused();
      if (!mounted) {
        return;
      }
      if (maximized != _maximized || focused != _active) {
        setState(() {
          _maximized = maximized;
          _active = focused;
        });
      }
    } catch (_) {}
  }

  @override
  void dispose() {
    if (CutefishWindowDragRegion.supported) {
      windowManager.removeListener(this);
    }
    super.dispose();
  }

  @override
  void onWindowFocus() {
    if (mounted) {
      setState(() => _active = true);
    }
  }

  @override
  void onWindowBlur() {
    if (mounted) {
      setState(() => _active = false);
    }
  }

  @override
  void onWindowMaximize() {
    if (mounted) {
      setState(() => _maximized = true);
    }
  }

  @override
  void onWindowUnmaximize() {
    if (mounted) {
      setState(() => _maximized = false);
    }
  }

  Future<void> _close() async {
    try {
      await windowManager.close();
    } catch (_) {}
  }

  Future<void> _minimize() async {
    try {
      await windowManager.minimize();
    } catch (_) {}
  }

  Future<void> _toggleMaximize() async {
    try {
      if (await windowManager.isMaximized()) {
        await windowManager.unmaximize();
      } else {
        await windowManager.maximize();
      }
    } catch (_) {}
  }

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final types = [_WindowControlKind.close, _WindowControlKind.minimize, _maximized ? _WindowControlKind.restore : _WindowControlKind.maximize];
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        for (var i = 0; i < types.length; i++) ...[
          if (i > 0) const SizedBox(width: 6),
          _WindowControlButton(
            type: types[i],
            dark: palette.isDark,
            active: _active,
            hovered: _hovered == i,
            pressed: _pressed == i,
            onEnter: () => setState(() => _hovered = i),
            onExit: () => setState(() {
              if (_hovered == i) {
                _hovered = -1;
              }
              if (_pressed == i) {
                _pressed = -1;
              }
            }),
            onDown: () => setState(() => _pressed = i),
            onUp: () => setState(() {
              if (_pressed == i) {
                _pressed = -1;
              }
            }),
            onTap: i == 0 ? _close : (i == 1 ? _minimize : _toggleMaximize),
          ),
        ],
      ],
    );
  }
}

enum _WindowControlKind { close, minimize, maximize, restore }

class _WindowControlButton extends StatelessWidget {
  final _WindowControlKind type;
  final bool dark;
  final bool active;
  final bool hovered;
  final bool pressed;
  final VoidCallback onEnter;
  final VoidCallback onExit;
  final VoidCallback onDown;
  final VoidCallback onUp;
  final VoidCallback onTap;

  const _WindowControlButton({
    required this.type,
    required this.dark,
    required this.active,
    required this.hovered,
    required this.pressed,
    required this.onEnter,
    required this.onExit,
    required this.onDown,
    required this.onUp,
    required this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      cursor: SystemMouseCursors.click,
      onEnter: (_) => onEnter(),
      onExit: (_) => onExit(),
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTapDown: (_) => onDown(),
        onTapUp: (_) => onUp(),
        onTapCancel: onUp,
        onTap: onTap,
        child: CustomPaint(
          size: const Size.square(22),
          painter: _WindowPlatePainter(type: type, dark: dark, active: active, hovered: hovered, pressed: pressed),
        ),
      ),
    );
  }
}

/// The plate and glyph of one window button, after cutefish-toolkit's
/// `ui/window_controls.cpp`.
class _WindowPlatePainter extends CustomPainter {
  final _WindowControlKind type;
  final bool dark;
  final bool active;
  final bool hovered;
  final bool pressed;

  const _WindowPlatePainter({required this.type, required this.dark, required this.active, required this.hovered, required this.pressed});

  @override
  void paint(Canvas canvas, Size size) {
    const white = Colors.white;
    const black = Colors.black;
    final side = size.shortestSide;
    final center = size.center(Offset.zero);
    final rect = Rect.fromCircle(center: center, radius: side / 2);
    final strong = active || hovered || pressed;
    final overlay = pressed ? 0.08 : (hovered ? 0.04 : 0.0);
    final body = dark ? 0.25 : 1.0;

    if (!dark) {
      canvas.drawCircle(
        center.translate(0, 1),
        side / 2,
        Paint()
          ..color = black.withValues(alpha: 0.04)
          ..maskFilter = const MaskFilter.blur(BlurStyle.normal, 1.6),
      );
    }

    canvas.save();
    canvas.clipPath(Path()..addOval(rect));
    // Lit a little in the middle of its lower half.
    canvas.drawRect(
      rect,
      Paint()
        ..shader = LinearGradient(
          begin: Alignment.centerLeft,
          end: Alignment.centerRight,
          colors: [
            white.withValues(alpha: 0.04 * body),
            white.withValues(alpha: 0.20 * body),
            white.withValues(alpha: 0.04 * body),
          ],
        ).createShader(Rect.fromLTWH(rect.left, 0, rect.width, 1)),
    );
    canvas.drawRect(
      rect,
      Paint()
        ..shader = LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          colors: [
            white.withValues(alpha: 0),
            white.withValues(alpha: 0),
            white.withValues(alpha: 0.32 * body),
            white.withValues(alpha: 0.32 * body),
          ],
          stops: const [0, 0.3, 0.75, 1],
        ).createShader(rect),
    );
    if (!dark) {
      // White along the inside of the top and bottom edges.
      canvas.drawRect(
        rect,
        Paint()
          ..shader = LinearGradient(
            begin: Alignment.topCenter,
            end: Alignment.bottomCenter,
            colors: [
              white,
              white,
              white.withValues(alpha: 0.5),
              white.withValues(alpha: 0.25),
              white.withValues(alpha: 0),
              white.withValues(alpha: 0),
              white.withValues(alpha: 0.3),
              white.withValues(alpha: 0.6),
              white,
              white,
            ],
            stops: const [0, 0.035, 0.07, 0.12, 0.25, 0.85, 0.93, 0.955, 0.97, 1],
          ).createShader(rect),
      );
    }
    if (overlay > 0) {
      final tint = dark ? white : black;
      canvas.drawRect(rect, Paint()..color = tint.withValues(alpha: overlay));
    }
    canvas.restore();

    if (dark) {
      // A half point dark line just outside the sides, fading out at the top
      // and bottom, and light just inside the top and the brighter bottom.
      final outer = rect.inflate(0.5);
      canvas.drawCircle(
        center,
        side / 2 + 0.5,
        Paint()
          ..style = PaintingStyle.stroke
          ..strokeWidth = 1
          ..shader = LinearGradient(
            begin: Alignment.topCenter,
            end: Alignment.bottomCenter,
            colors: [black.withValues(alpha: 0), black.withValues(alpha: 0.45), black.withValues(alpha: 0.45), black.withValues(alpha: 0)],
            stops: const [0, 0.32, 0.68, 1],
          ).createShader(outer),
      );
      final inner = rect.deflate(0.25);
      canvas.drawCircle(
        center,
        side / 2 - 0.25,
        Paint()
          ..style = PaintingStyle.stroke
          ..strokeWidth = 1
          ..shader = LinearGradient(
            begin: Alignment.topCenter,
            end: Alignment.bottomCenter,
            colors: [white.withValues(alpha: 0.55), white.withValues(alpha: 0.08), white.withValues(alpha: 0.05), white.withValues(alpha: 0.62)],
            stops: const [0, 0.22, 0.7, 1],
          ).createShader(inner),
      );
    } else {
      // The light plate's thin rim, darkest at the middle of its height.
      final rimRect = rect.deflate(0.5);
      canvas.drawCircle(
        center,
        side / 2 - 0.5,
        Paint()
          ..style = PaintingStyle.stroke
          ..strokeWidth = 1
          ..shader = LinearGradient(
            begin: Alignment.topCenter,
            end: Alignment.bottomCenter,
            colors: [black.withValues(alpha: 0.10), black.withValues(alpha: 0.32), black.withValues(alpha: 0.14)],
            stops: const [0, 0.5, 1],
          ).createShader(rimRect),
      );
    }

    // The glyph, 14 px in the 22 px plate, in the toolkit's own paths.
    final iconSize = side * 14 / 22;
    final k = iconSize / 14;
    final origin = center - Offset(iconSize / 2, iconSize / 2);
    final ink = (dark ? white : const Color(0xFF0C0C0C)).withValues(alpha: strong ? 1.0 : 0.72);
    final glyph = _glyphPath(type, k).shift(origin);
    canvas.drawPath(
      glyph,
      Paint()
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1.12 * k
        ..strokeCap = StrokeCap.round
        ..strokeJoin = StrokeJoin.round
        ..color = ink,
    );
  }

  static Path _glyphPath(_WindowControlKind type, double k) {
    final p = Path();
    switch (type) {
      case _WindowControlKind.close:
        p.moveTo(3.967 * k, 3.967 * k);
        p.lineTo(10.033 * k, 10.033 * k);
        p.moveTo(10.033 * k, 3.967 * k);
        p.lineTo(3.967 * k, 10.033 * k);
      case _WindowControlKind.minimize:
        p.moveTo(3.267 * k, 6.4 * k);
        p.lineTo(10.733 * k, 6.4 * k);
      case _WindowControlKind.maximize:
        p.moveTo(7.5 * k, 3.6 * k);
        p.lineTo(10.4 * k, 3.6 * k);
        p.lineTo(10.4 * k, 6.5 * k);
        p.moveTo(6.5 * k, 10.4 * k);
        p.lineTo(3.6 * k, 10.4 * k);
        p.lineTo(3.6 * k, 7.5 * k);
      case _WindowControlKind.restore:
        p.moveTo(8.45 * k, 3.05 * k);
        p.lineTo(8.45 * k, 5.55 * k);
        p.lineTo(10.95 * k, 5.55 * k);
        p.moveTo(5.55 * k, 10.95 * k);
        p.lineTo(5.55 * k, 8.45 * k);
        p.lineTo(3.05 * k, 8.45 * k);
    }
    return p;
  }

  @override
  bool shouldRepaint(_WindowPlatePainter oldDelegate) {
    return oldDelegate.type != type ||
        oldDelegate.dark != dark ||
        oldDelegate.active != active ||
        oldDelegate.hovered != hovered ||
        oldDelegate.pressed != pressed;
  }
}

/// The top of the sidebar: room for the window buttons, and a drag area
/// beside them, as Cutefish's own windows leave the top left corner free.
class _CutefishWindowBar extends StatelessWidget {
  const _CutefishWindowBar();

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: 46,
      child: Stack(
        children: [
          if (CutefishWindowDragRegion.supported)
            const Positioned.fill(
              child: CutefishWindowDragRegion(child: SizedBox.expand()),
            ),
          const Positioned(left: 8, top: 8, child: CutefishWindowControls()),
        ],
      ),
    );
  }
}

/// The window's first column: the primary places as category tiles two to a
/// row, the rest as rows under them, under the window buttons.
class CutefishSidebar extends StatelessWidget {
  final List<CutefishDestination> destinations;
  final int selectedIndex;
  final ValueChanged<int> onDestinationSelected;

  /// Tiles are the first [tileCount] destinations.
  final int tileCount;
  final Widget? footer;

  const CutefishSidebar({
    required this.destinations,
    required this.selectedIndex,
    required this.onDestinationSelected,
    this.tileCount = 2,
    this.footer,
    super.key,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final tiles = destinations.take(tileCount).toList();
    final rows = destinations.skip(tileCount).toList();
    final rowOffset = tiles.length;

    return Container(
      width: CutefishMetrics.sidebarWidth,
      decoration: BoxDecoration(
        color: palette.sidebarBackground,
        border: Border(right: BorderSide(color: palette.separator, width: 1)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          const _CutefishWindowBar(),
          Expanded(
            child: ListView(
              padding: const EdgeInsets.fromLTRB(12, 0, 12, 12),
              children: [
                Row(
                  children: [
                    for (var i = 0; i < tiles.length; i++) ...[
                      if (i > 0) const SizedBox(width: 8),
                      Expanded(
                        child: _SidebarTile(
                          destination: tiles[i],
                          selected: selectedIndex == i,
                          onTap: () => onDestinationSelected(i),
                        ),
                      ),
                    ],
                  ],
                ),
                if (rows.isNotEmpty) const SizedBox(height: 14),
                for (var i = 0; i < rows.length; i++)
                  _SidebarRow(
                    destination: rows[i],
                    selected: selectedIndex == rowOffset + i,
                    onTap: () => onDestinationSelected(rowOffset + i),
                  ),
                if (footer != null) ...[
                  const SizedBox(height: 16),
                  footer!,
                ],
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _SidebarTile extends StatelessWidget {
  final CutefishDestination destination;
  final bool selected;
  final VoidCallback onTap;

  const _SidebarTile({required this.destination, required this.selected, required this.onTap});

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final fill = cutefishSelectedFill(palette.highlight);
    final labelColor = selected ? Colors.white : palette.text;

    return Material(
      color: selected ? fill : palette.tile,
      borderRadius: BorderRadius.circular(CutefishMetrics.bigRadius),
      clipBehavior: Clip.antiAlias,
      child: InkWell(
        onTap: onTap,
        hoverColor: palette.rowHovered,
        child: SizedBox(
          height: 58,
          child: Padding(
            padding: const EdgeInsets.all(8),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                Container(
                  width: 24,
                  height: 24,
                  decoration: BoxDecoration(
                    shape: BoxShape.circle,
                    color: selected ? Colors.white : palette.highlight,
                  ),
                  alignment: Alignment.center,
                  child: Icon(
                    destination.icon,
                    size: 15,
                    color: selected ? palette.highlight : Colors.white,
                  ),
                ),
                Text(
                  destination.label,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(fontSize: 12.5, fontWeight: FontWeight.w600, color: labelColor),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

class _SidebarRow extends StatelessWidget {
  final CutefishDestination destination;
  final bool selected;
  final VoidCallback onTap;

  const _SidebarRow({required this.destination, required this.selected, required this.onTap});

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    return Padding(
      padding: const EdgeInsets.only(bottom: 2),
      child: Material(
        color: selected ? palette.sidebarSelection : Colors.transparent,
        borderRadius: BorderRadius.circular(CutefishMetrics.mediumRadius),
        clipBehavior: Clip.antiAlias,
        child: InkWell(
          onTap: onTap,
          hoverColor: palette.rowHovered,
          child: SizedBox(
            height: 32,
            child: Padding(
              padding: const EdgeInsets.symmetric(horizontal: 8),
              child: Row(
                children: [
                  Icon(destination.icon, size: 16, color: palette.text.withValues(alpha: 0.8)),
                  const SizedBox(width: 9),
                  Expanded(
                    child: Text(
                      destination.label,
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(fontSize: 13, color: palette.text),
                    ),
                  ),
                ],
              ),
            ),
          ),
        ),
      ),
    );
  }
}

/// The heading over a page: its name, a quiet second line and the page's
/// tools on the right, on the window buttons' line as Passwords has it.
class CutefishPageHeader extends StatelessWidget {
  final String title;
  final String? subtitle;
  final List<Widget> actions;

  const CutefishPageHeader({
    required this.title,
    this.subtitle,
    this.actions = const [],
    super.key,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    return Padding(
      padding: const EdgeInsets.fromLTRB(24, 18, 24, 12),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.center,
        children: [
          Expanded(
            child: CutefishWindowDragRegion(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                mainAxisSize: MainAxisSize.min,
                children: [
                  Text(
                    title,
                    maxLines: 1,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(fontSize: 22, fontWeight: FontWeight.w700, color: palette.text, height: 1.2),
                  ),
                  if (subtitle != null)
                    Padding(
                      padding: const EdgeInsets.only(top: 2),
                      child: Text(
                        subtitle!,
                        maxLines: 1,
                        overflow: TextOverflow.ellipsis,
                        style: TextStyle(fontSize: 12.5, color: palette.disabledText),
                      ),
                    ),
                ],
              ),
            ),
          ),
          if (actions.isNotEmpty) ...[
            const SizedBox(width: 12),
            Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                for (var i = 0; i < actions.length; i++) ...[
                  if (i > 0) const SizedBox(width: 6),
                  actions[i],
                ],
              ],
            ),
          ],
        ],
      ),
    );
  }
}

/// A white card with the desktop's 12 corner radius and 16 / 12 padding.
class CutefishCard extends StatelessWidget {
  final Widget child;
  final EdgeInsetsGeometry padding;
  final Color? color;

  const CutefishCard({
    required this.child,
    this.padding = const EdgeInsets.symmetric(horizontal: CutefishMetrics.cardPaddingH, vertical: CutefishMetrics.cardPaddingV),
    this.color,
    super.key,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    return Container(
      decoration: BoxDecoration(
        color: color ?? palette.secondBackground,
        borderRadius: BorderRadius.circular(CutefishMetrics.bigRadius),
      ),
      clipBehavior: Clip.antiAlias,
      child: Padding(padding: padding, child: child),
    );
  }
}

/// A section label over a card: 8 above it and in line with the card's text.
class CutefishSectionLabel extends StatelessWidget {
  final String text;
  final EdgeInsetsGeometry padding;

  const CutefishSectionLabel(this.text, {this.padding = const EdgeInsets.fromLTRB(16, 0, 16, 8), super.key});

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    return Padding(
      padding: padding,
      child: Text(
        text,
        style: TextStyle(fontSize: 12, fontWeight: FontWeight.w600, color: palette.disabledText),
      ),
    );
  }
}

/// A card row: the label on the left, the control or value on the right,
/// 44 high, with a hairline under it inset at both ends by 16.
class CutefishRow extends StatelessWidget {
  final String label;
  final String? description;
  final Widget? trailing;
  final Widget? leading;
  final bool showDivider;
  final VoidCallback? onTap;

  const CutefishRow({
    required this.label,
    this.description,
    this.trailing,
    this.leading,
    this.showDivider = true,
    this.onTap,
    super.key,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final content = ConstrainedBox(
      constraints: BoxConstraints(minHeight: description == null ? CutefishMetrics.rowHeight : CutefishMetrics.twoLineRowHeight),
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: CutefishMetrics.cardPaddingH, vertical: 6),
        child: Row(
          children: [
            if (leading != null) ...[leading!, const SizedBox(width: 12)],
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                mainAxisSize: MainAxisSize.min,
                children: [
                  Text(label, style: TextStyle(fontSize: 13, color: palette.text)),
                  if (description != null)
                    Padding(
                      padding: const EdgeInsets.only(top: 2),
                      child: Text(description!, style: TextStyle(fontSize: 11.5, color: palette.disabledText)),
                    ),
                ],
              ),
            ),
            if (trailing != null) ...[
              const SizedBox(width: 12),
              trailing!,
            ],
          ],
        ),
      ),
    );
    return Column(
      mainAxisSize: MainAxisSize.min,
      children: [
        if (onTap != null) InkWell(onTap: onTap, hoverColor: palette.rowHovered, child: content) else content,
        if (showDivider)
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: CutefishMetrics.cardPaddingH),
            child: Container(height: 1, color: palette.separator),
          ),
      ],
    );
  }
}

/// A rounded square plate with a glyph, as a device or category mark.
class CutefishIconTile extends StatelessWidget {
  final IconData? icon;
  final Widget? child;
  final double size;
  final Color? background;
  final Color? foreground;

  const CutefishIconTile({
    this.icon,
    this.child,
    this.size = 36,
    this.background,
    this.foreground,
    super.key,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    return Container(
      width: size,
      height: size,
      decoration: BoxDecoration(
        color: background ?? palette.alternateBackground,
        borderRadius: BorderRadius.circular(size * 0.28),
      ),
      alignment: Alignment.center,
      child: child ?? Icon(icon, size: size * 0.55, color: foreground ?? palette.text.withValues(alpha: 0.72)),
    );
  }
}

/// The quiet pill button on the left of a dialog's footer or a page header.
class CutefishPillButton extends StatelessWidget {
  final String label;
  final IconData? icon;
  final VoidCallback? onTap;
  final bool prominent;
  final bool destructive;

  const CutefishPillButton({
    required this.label,
    this.icon,
    this.onTap,
    this.prominent = false,
    this.destructive = false,
    super.key,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final style = ButtonStyle(
      backgroundColor: WidgetStateProperty.resolveWith((states) {
        if (states.contains(WidgetState.disabled)) {
          return (prominent ? palette.highlight : palette.text).withValues(alpha: prominent ? 0.4 : 0.03);
        }
        if (prominent) {
          return destructive ? palette.destructive : palette.highlight;
        }
        if (states.contains(WidgetState.pressed)) {
          return palette.text.withValues(alpha: 0.165);
        }
        if (states.contains(WidgetState.hovered)) {
          return palette.text.withValues(alpha: 0.11);
        }
        return palette.text.withValues(alpha: 0.0756);
      }),
      foregroundColor: WidgetStatePropertyAll(prominent ? Colors.white : palette.text),
      overlayColor: const WidgetStatePropertyAll(Colors.transparent),
      minimumSize: const WidgetStatePropertyAll(Size(0, 34)),
      padding: const WidgetStatePropertyAll(EdgeInsets.symmetric(horizontal: 18, vertical: 8)),
      shape: WidgetStatePropertyAll(RoundedRectangleBorder(borderRadius: BorderRadius.circular(CutefishMetrics.mediumRadius))),
      textStyle: WidgetStatePropertyAll(TextStyle(fontSize: 13, fontWeight: prominent ? FontWeight.w600 : FontWeight.w500)),
      iconSize: const WidgetStatePropertyAll(17),
      elevation: const WidgetStatePropertyAll(0),
      shadowColor: const WidgetStatePropertyAll(Colors.transparent),
    );
    if (icon != null) {
      return FilledButton.icon(style: style, onPressed: onTap, icon: Icon(icon), label: Text(label));
    }
    return FilledButton(style: style, onPressed: onTap, child: Text(label));
  }
}

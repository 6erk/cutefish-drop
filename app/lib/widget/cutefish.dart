import 'package:flutter/material.dart';
import 'package:localsend_app/config/theme.dart';
import 'package:localsend_app/gen/assets.gen.dart';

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

/// The window's first column: the primary places as category tiles two to a
/// row, the rest as rows under them. Cutefish's Passwords window has this
/// shape, with its tiles, counts and section lines.
class CutefishSidebar extends StatelessWidget {
  final String title;
  final List<CutefishDestination> destinations;
  final int selectedIndex;
  final ValueChanged<int> onDestinationSelected;

  /// Tiles are the first [tileCount] destinations.
  final int tileCount;
  final Widget? footer;

  const CutefishSidebar({
    required this.title,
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
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 18, 16, 16),
            child: Row(
              children: [
                const CutefishAppMark(size: 26),
                const SizedBox(width: 9),
                Expanded(
                  child: Text(
                    title,
                    maxLines: 1,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      fontSize: 16,
                      fontWeight: FontWeight.w700,
                      color: palette.text,
                    ),
                  ),
                ),
              ],
            ),
          ),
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

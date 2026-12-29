import 'package:flutter/material.dart';
import 'package:localsend_app/config/theme.dart';
import 'package:localsend_app/widget/cutefish.dart';
import 'package:localsend_app/widget/responsive_builder.dart';

/// A card-shaped choice, as the desktop's category tiles: a glyph in an accent
/// badge over the name.
class BigButton extends StatelessWidget {
  static const double desktopWidth = 112.0;
  static const double mobileWidth = 96.0;

  final IconData icon;
  final String label;
  final bool filled;
  final double? width;
  final VoidCallback onTap;

  const BigButton({
    required this.icon,
    required this.label,
    required this.filled,
    this.width,
    required this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final sizingInformation = SizingInformation(MediaQuery.sizeOf(context).width);
    final buttonWidth = width ?? (sizingInformation.isDesktop ? desktopWidth : mobileWidth);
    final foreground = filled ? Colors.white : palette.text;

    return SizedBox(
      width: buttonWidth,
      height: 78,
      child: Material(
        color: filled ? cutefishSelectedFill(palette.highlight) : palette.secondBackground,
        borderRadius: BorderRadius.circular(CutefishMetrics.bigRadius),
        clipBehavior: Clip.antiAlias,
        child: InkWell(
          onTap: onTap,
          hoverColor: filled ? Colors.white.withValues(alpha: 0.08) : palette.rowHovered,
          child: Padding(
            padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 10),
            child: Column(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                Container(
                  width: 28,
                  height: 28,
                  decoration: BoxDecoration(
                    shape: BoxShape.circle,
                    color: filled ? Colors.white.withValues(alpha: 0.22) : palette.highlight,
                  ),
                  alignment: Alignment.center,
                  child: Icon(icon, size: 16, color: Colors.white),
                ),
                FittedBox(
                  alignment: Alignment.bottomCenter,
                  child: Text(
                    label,
                    maxLines: 1,
                    style: TextStyle(fontSize: 12.5, fontWeight: FontWeight.w600, color: foreground),
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

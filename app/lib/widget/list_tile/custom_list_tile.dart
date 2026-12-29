import 'package:flutter/material.dart';
import 'package:localsend_app/config/theme.dart';
import 'package:localsend_app/widget/tv_focus_ring.dart';

/// A device row: a white card with the desktop's 12 corner radius, the mark
/// on the left, the name and its quiet second line, and the tools at the end.
class CustomListTile extends StatelessWidget {
  final Widget? icon;
  final Widget title;
  final Widget subTitle;
  final Widget? trailing;
  final EdgeInsets padding;
  final VoidCallback? onTap;

  const CustomListTile({
    this.icon,
    required this.title,
    required this.subTitle,
    this.trailing,
    this.padding = const EdgeInsets.symmetric(horizontal: 14, vertical: 11),
    this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final shape = RoundedRectangleBorder(borderRadius: BorderRadius.circular(CutefishMetrics.bigRadius));
    return Material(
      color: palette.secondBackground,
      shape: shape,
      clipBehavior: Clip.antiAlias,
      child: InkWell(
        onTap: onTap,
        hoverColor: palette.rowHovered,
        child: TvFocusRing(
          shape: shape,
          child: Padding(
            padding: padding,
            child: Row(
              children: [
                if (icon != null) ...[
                  icon!,
                  const SizedBox(width: 12),
                ],
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      FittedBox(
                        fit: BoxFit.scaleDown,
                        alignment: Alignment.centerLeft,
                        child: title,
                      ),
                      const SizedBox(height: 3),
                      subTitle,
                    ],
                  ),
                ),
                ?trailing,
              ],
            ),
          ),
        ),
      ),
    );
  }
}

import 'package:flutter/material.dart';
import 'package:localsend_app/config/theme.dart';

/// A round-ish tool button for a page header, as the desktop draws its header
/// plates: a 30 point square, 9 point corners, a faint fill over the window.
class CustomIconButton extends StatelessWidget {
  final VoidCallback? onPressed;
  final Widget child;

  const CustomIconButton({
    required this.onPressed,
    required this.child,
    super.key,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    return IconButton(
      onPressed: onPressed,
      style: IconButton.styleFrom(
        foregroundColor: palette.text,
        disabledForegroundColor: palette.disabledText.withValues(alpha: 0.5),
        backgroundColor: palette.text.withValues(alpha: 0.0756),
        disabledBackgroundColor: palette.text.withValues(alpha: 0.03),
        hoverColor: palette.text.withValues(alpha: 0.11),
        highlightColor: palette.text.withValues(alpha: 0.165),
        iconSize: 18,
        fixedSize: const Size(30, 30),
        minimumSize: const Size(30, 30),
        maximumSize: const Size(30, 30),
        padding: EdgeInsets.zero,
        tapTargetSize: MaterialTapTargetSize.shrinkWrap,
        shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(9)),
      ),
      icon: IconTheme.merge(
        data: const IconThemeData(size: 18),
        child: child,
      ),
    );
  }
}

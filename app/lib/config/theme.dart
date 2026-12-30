import 'dart:async';
import 'dart:io';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:localsend_app/model/persistence/color_mode.dart';
import 'package:localsend_app/provider/device_info_provider.dart';
import 'package:localsend_app/util/native/platform_check.dart';
import 'package:localsend_app/util/ui/dynamic_colors.dart';
import 'package:refena_flutter/refena_flutter.dart' hide ChangeNotifier;
import 'package:yaru/yaru.dart' as yaru;

final _borderRadius = BorderRadius.circular(8);

/// Cutefish's accent palette, in the order of `AccentColor` in its
/// `services.conf` (cutefish-toolkit, `ui/theme.h`).
const cutefishAccents = <Color>[
  Color(0xFF1A76FF), // blue
  Color(0xFFFF5C6D), // red
  Color(0xFF35BF56), // green
  Color(0xFF8266FF), // purple
  Color(0xFFCA64AC), // pink
  Color(0xFFFEA042), // orange
  Color(0xFF4F596B), // grey
];

/// The desktop settings the app follows: `~/.config/cutefish/services.conf`,
/// `[Appearance]`.
class CutefishSystemConfig {
  /// `DarkMode=`, or null when the file or the key is missing.
  final bool? darkMode;

  /// `AccentColor=`, an index into [cutefishAccents], or null.
  final int? accentIndex;

  /// `Font=`, the family the desktop uses for its own windows.
  final String? fontFamily;

  const CutefishSystemConfig({this.darkMode, this.accentIndex, this.fontFamily});

  static CutefishSystemConfig? _cached;
  static bool _read = false;
  static DateTime? _stamp;
  static DateTime? _lastModified;

  static final _CutefishConfigNotifier _changes = _CutefishConfigNotifier();
  static bool _watching = false;

  /// Fires when the desktop changes the appearance while the app is running.
  /// A watch on the config directory does the work; a slow poll catches what
  /// a watch can miss, such as an atomic rename or a missing directory.
  static Listenable get changes {
    _startWatching();
    return _changes;
  }

  static CutefishSystemConfig get current {
    if (!_read) {
      _read = true;
      _lastModified = null;
      _cached = _load();
      _stamp = _lastModified;
    }
    return _cached ?? const CutefishSystemConfig();
  }

  /// Reads the file again when the desktop changed it since the last look.
  static CutefishSystemConfig refresh() {
    final file = _file();
    final stamp = (file != null && file.existsSync()) ? file.lastModifiedSync() : null;
    if (!_read || stamp != _stamp) {
      _read = true;
      _lastModified = null;
      _cached = _load();
      _stamp = _lastModified;
    }
    return _cached ?? const CutefishSystemConfig();
  }

  static void _startWatching() {
    if (_watching || !checkPlatform([TargetPlatform.linux])) {
      return;
    }
    final file = _file();
    if (file == null) {
      return;
    }
    _watching = true;
    current;

    void check() {
      final before = _cached ?? const CutefishSystemConfig();
      final after = refresh();
      if (before.darkMode != after.darkMode || before.accentIndex != after.accentIndex || before.fontFamily != after.fontFamily) {
        _changes.changed();
      }
    }

    try {
      final dir = file.parent;
      if (dir.existsSync() && FileSystemEntity.isWatchSupported) {
        dir.watch().listen(
          (_) {
            // Let the write finish, then look.
            scheduleMicrotask(check);
          },
          onError: (_) {},
        );
      }
    } catch (_) {
      // A watch is only an accelerator; the poll below still catches changes.
    }
    Timer.periodic(const Duration(seconds: 1), (_) => check());
  }

  static File? _file() {
    if (!checkPlatform([TargetPlatform.linux])) {
      return null;
    }
    final configHome = Platform.environment['XDG_CONFIG_HOME'];
    final home = Platform.environment['HOME'];
    final base = (configHome == null || configHome.isEmpty) ? (home == null ? null : '$home/.config') : configHome;
    if (base == null) {
      return null;
    }
    return File('$base/cutefish/services.conf');
  }

  static CutefishSystemConfig? _load() {
    try {
      final file = _file();
      if (file == null || !file.existsSync()) {
        return null;
      }
      _lastModified = file.lastModifiedSync();
      bool? darkMode;
      int? accentIndex;
      String? fontFamily;
      var inAppearance = false;
      for (final raw in file.readAsLinesSync()) {
        final line = raw.trim();
        if (line.startsWith('[') && line.endsWith(']')) {
          inAppearance = line.substring(1, line.length - 1).trim().toLowerCase() == 'appearance';
          continue;
        }
        if (!inAppearance) {
          continue;
        }
        final eq = line.indexOf('=');
        if (eq < 0) {
          continue;
        }
        final key = line.substring(0, eq).trim().toLowerCase();
        final value = line.substring(eq + 1).trim();
        switch (key) {
          case 'darkmode':
            if (value == 'true' || value == 'false') {
              darkMode = value == 'true';
            }
          case 'accentcolor':
            final index = int.tryParse(value);
            if (index != null && index >= 0 && index < cutefishAccents.length) {
              accentIndex = index;
            }
          case 'font':
            if (value.isNotEmpty) {
              fontFamily = value;
            }
        }
      }
      return CutefishSystemConfig(darkMode: darkMode, accentIndex: accentIndex, fontFamily: fontFamily);
    } catch (_) {
      return null;
    }
  }

  Color get accent => cutefishAccents[accentIndex ?? 0];
}

class _CutefishConfigNotifier extends ChangeNotifier {
  void changed() => notifyListeners();
}

/// The desktop's colours and metrics for one brightness.
class CutefishPalette {
  final Brightness brightness;

  /// The accent the user chose in Cutefish Settings.
  final Color highlight;

  final Color background;
  final Color secondBackground;
  final Color alternateBackground;
  final Color text;
  final Color disabledText;
  final Color destructive;
  final Color sidebarBackground;
  final Color sidebarSelection;
  final Color separator;
  final Color tile;
  final Color rowHovered;
  final Color pressed;

  CutefishPalette._({
    required this.brightness,
    required this.highlight,
    required this.background,
    required this.secondBackground,
    required this.alternateBackground,
    required this.text,
    required this.disabledText,
    required this.destructive,
    required this.sidebarBackground,
    required this.sidebarSelection,
    required this.separator,
    required this.tile,
    required this.rowHovered,
    required this.pressed,
  });

  factory CutefishPalette.of(BuildContext context) {
    final theme = Theme.of(context);
    return CutefishPalette(
      brightness: theme.brightness,
      accent: theme.colorScheme.primary,
    );
  }

  factory CutefishPalette({
    required Brightness brightness,
    Color? accent,
    bool oled = false,
  }) {
    final highlight = accent ?? CutefishSystemConfig.current.accent;
    if (brightness == Brightness.dark) {
      const text = Color(0xFFFFFFFF);
      const disabled = Color(0xFF888888);
      return CutefishPalette._(
        brightness: brightness,
        highlight: highlight,
        // As in Cutefish Files: the sidebar is the darker surface, the page
        // beside it the lighter one, and cards sit a step above the page.
        background: oled ? const Color(0xFF121213) : const Color(0xFF262627),
        secondBackground: oled ? const Color(0xFF232324) : const Color(0xFF2C2C2D),
        alternateBackground: oled ? const Color(0xFF333334) : const Color(0xFF3C3C3D),
        text: text,
        disabledText: disabled,
        destructive: const Color(0xFFFF453A),
        sidebarBackground: oled ? const Color(0xFF000000) : const Color(0xFF1C1C1D),
        sidebarSelection: text.withValues(alpha: 0.10),
        separator: text.withValues(alpha: 0.12),
        tile: text.withValues(alpha: 0.10),
        rowHovered: text.withValues(alpha: 0.06),
        pressed: text.withValues(alpha: 0.10),
      );
    }
    const text = Color(0xFF323238);
    const disabled = Color(0xFF64646E);
    return CutefishPalette._(
      brightness: brightness,
      highlight: highlight,
      background: const Color(0xFFF5F6FA),
      secondBackground: const Color(0xFFFFFFFF),
      alternateBackground: const Color(0xFFF2F4F5),
      text: text,
      disabledText: disabled,
      destructive: const Color(0xFFD92D20),
      sidebarBackground: const Color(0xFFE9EAEE),
      sidebarSelection: text.withValues(alpha: 0.07),
      separator: text.withValues(alpha: 0.08),
      tile: const Color(0xFFFFFFFF),
      rowHovered: text.withValues(alpha: 0.04),
      pressed: text.withValues(alpha: 0.07),
    );
  }

  bool get isDark => brightness == Brightness.dark;

  Color get onHighlight => Colors.white;

  /// The muted text colour for secondary lines, the same as [disabledText].
  Color get secondaryText => disabledText;

  /// Warnings and errors that are not destructive actions: Cutefish's orange,
  /// darkened in the light theme so it reads on white.
  Color get warningText => isDark ? const Color(0xFFFEA042) : const Color(0xFFB45600);
}

/// The small radii and paddings the desktop's windows use.
class CutefishMetrics {
  static const double smallRadius = 8;
  static const double mediumRadius = 10;
  static const double bigRadius = 12;
  static const double hugeRadius = 14;
  static const double windowRadius = 14;

  static const double pagePadding = 24;
  static const double cardPaddingH = 16;
  static const double cardPaddingV = 12;
  static const double cardSpacing = 12;
  static const double rowHeight = 44;
  static const double twoLineRowHeight = 56;
  static const double sidebarWidth = 228;
}

ThemeData getTheme(ColorMode colorMode, Color customColor, Brightness brightness, DynamicColors? dynamicColors, {required bool isTv}) {
  final ThemeData theme;
  if (colorMode == ColorMode.yaru) {
    theme = _getYaruTheme(brightness);
  } else {
    Color? accent;
    switch (colorMode) {
      case ColorMode.custom:
        accent = customColor;
      case ColorMode.system:
        accent = dynamicColors == null ? null : (brightness == Brightness.light ? dynamicColors.light.primary : dynamicColors.dark.primary);
      case ColorMode.localsend:
      case ColorMode.oled:
      case ColorMode.yaru:
        accent = null;
    }
    theme = buildCutefishTheme(
      brightness: brightness,
      accent: accent,
      oled: colorMode == ColorMode.oled,
    );
  }
  return isTv ? _withFocusRing(theme) : theme;
}

/// The theme of a Cutefish window: the desktop's colours, corners, rows and
/// controls from cutefish-toolkit.
ThemeData buildCutefishTheme({
  required Brightness brightness,
  Color? accent,
  bool oled = false,
}) {
  final palette = CutefishPalette(brightness: brightness, accent: accent, oled: oled);
  final fontFamily = CutefishSystemConfig.current.fontFamily ?? 'Noto Sans';
  final highlight = palette.highlight;
  final onHighlight = palette.onHighlight;
  final text = palette.text;
  final textButtonBackground = text.withValues(alpha: palette.isDark ? 0.0756 : 0.0756);

  final colorScheme = ColorScheme.fromSeed(seedColor: highlight, brightness: brightness).copyWith(
    primary: highlight,
    onPrimary: onHighlight,
    primaryContainer: highlight.withValues(alpha: 0.16),
    onPrimaryContainer: text,
    secondary: highlight,
    onSecondary: onHighlight,
    secondaryContainer: palette.alternateBackground,
    onSecondaryContainer: text,
    tertiary: highlight,
    onTertiary: onHighlight,
    error: palette.destructive,
    onError: Colors.white,
    surface: palette.background,
    onSurface: text,
    onSurfaceVariant: palette.disabledText,
    surfaceContainerLowest: palette.secondBackground,
    surfaceContainerLow: palette.secondBackground,
    surfaceContainer: palette.secondBackground,
    surfaceContainerHigh: palette.secondBackground,
    surfaceContainerHighest: palette.alternateBackground,
    outline: text.withValues(alpha: palette.isDark ? 0.28 : 0.2),
    outlineVariant: palette.separator,
    shadow: Colors.black,
    scrim: Colors.black,
    inverseSurface: palette.isDark ? const Color(0xFFF5F6FA) : const Color(0xFF2C2C2D),
    onInverseSurface: palette.isDark ? const Color(0xFF323238) : Colors.white,
    surfaceTint: Colors.transparent,
  );

  final baseTextTheme = Typography.material2021(platform: TargetPlatform.linux).white.apply(
    bodyColor: text,
    displayColor: text,
    fontFamily: fontFamily,
  );
  final textTheme = baseTextTheme.copyWith(
    displayLarge: baseTextTheme.displayLarge?.copyWith(fontSize: 40, fontWeight: FontWeight.w700, letterSpacing: 0),
    displayMedium: baseTextTheme.displayMedium?.copyWith(fontSize: 34, fontWeight: FontWeight.w700, letterSpacing: 0),
    displaySmall: baseTextTheme.displaySmall?.copyWith(fontSize: 28, fontWeight: FontWeight.w700, letterSpacing: 0),
    headlineLarge: baseTextTheme.headlineLarge?.copyWith(fontSize: 24, fontWeight: FontWeight.w700, letterSpacing: 0),
    headlineMedium: baseTextTheme.headlineMedium?.copyWith(fontSize: 21, fontWeight: FontWeight.w700, letterSpacing: 0),
    headlineSmall: baseTextTheme.headlineSmall?.copyWith(fontSize: 19, fontWeight: FontWeight.w700, letterSpacing: 0),
    titleLarge: baseTextTheme.titleLarge?.copyWith(fontSize: 15, fontWeight: FontWeight.w700, letterSpacing: 0),
    titleMedium: baseTextTheme.titleMedium?.copyWith(fontSize: 13, fontWeight: FontWeight.w600, letterSpacing: 0),
    titleSmall: baseTextTheme.titleSmall?.copyWith(fontSize: 12, fontWeight: FontWeight.w600, letterSpacing: 0),
    bodyLarge: baseTextTheme.bodyLarge?.copyWith(fontSize: 14, height: 1.35, letterSpacing: 0),
    bodyMedium: baseTextTheme.bodyMedium?.copyWith(fontSize: 13, height: 1.35, letterSpacing: 0),
    bodySmall: baseTextTheme.bodySmall?.copyWith(fontSize: 11.5, height: 1.3, color: palette.disabledText, letterSpacing: 0),
    labelLarge: baseTextTheme.labelLarge?.copyWith(fontSize: 13, fontWeight: FontWeight.w500, letterSpacing: 0),
    labelMedium: baseTextTheme.labelMedium?.copyWith(fontSize: 12, fontWeight: FontWeight.w500, letterSpacing: 0),
    labelSmall: baseTextTheme.labelSmall?.copyWith(fontSize: 10.5, fontWeight: FontWeight.w500, letterSpacing: 0),
  );

  final buttonShape = RoundedRectangleBorder(borderRadius: BorderRadius.circular(CutefishMetrics.mediumRadius));
  final prominentButton = ButtonStyle(
    backgroundColor: WidgetStateProperty.resolveWith((states) {
      if (states.contains(WidgetState.disabled)) {
        return highlight.withValues(alpha: 0.4);
      }
      return highlight;
    }),
    foregroundColor: WidgetStatePropertyAll(onHighlight),
    overlayColor: WidgetStatePropertyAll(Colors.white.withValues(alpha: 0.12)),
    elevation: const WidgetStatePropertyAll(0),
    shadowColor: const WidgetStatePropertyAll(Colors.transparent),
    surfaceTintColor: const WidgetStatePropertyAll(Colors.transparent),
    minimumSize: const WidgetStatePropertyAll(Size(0, 34)),
    padding: const WidgetStatePropertyAll(EdgeInsets.symmetric(horizontal: 16, vertical: 8)),
    shape: WidgetStatePropertyAll(buttonShape),
    textStyle: WidgetStatePropertyAll(TextStyle(fontFamily: fontFamily, fontSize: 13, fontWeight: FontWeight.w600)),
    iconSize: const WidgetStatePropertyAll(17),
  );
  final regularButton = ButtonStyle(
    backgroundColor: WidgetStateProperty.resolveWith((states) {
      if (states.contains(WidgetState.disabled)) {
        return text.withValues(alpha: 0.03);
      }
      if (states.contains(WidgetState.pressed)) {
        return text.withValues(alpha: 0.165);
      }
      if (states.contains(WidgetState.hovered)) {
        return text.withValues(alpha: 0.11);
      }
      return textButtonBackground;
    }),
    foregroundColor: WidgetStateProperty.resolveWith((states) {
      return states.contains(WidgetState.disabled) ? palette.disabledText : text;
    }),
    overlayColor: const WidgetStatePropertyAll(Colors.transparent),
    elevation: const WidgetStatePropertyAll(0),
    shadowColor: const WidgetStatePropertyAll(Colors.transparent),
    surfaceTintColor: const WidgetStatePropertyAll(Colors.transparent),
    minimumSize: const WidgetStatePropertyAll(Size(0, 32)),
    padding: const WidgetStatePropertyAll(EdgeInsets.symmetric(horizontal: 14, vertical: 7)),
    shape: WidgetStatePropertyAll(buttonShape),
    textStyle: WidgetStatePropertyAll(TextStyle(fontFamily: fontFamily, fontSize: 13, fontWeight: FontWeight.w500)),
    iconSize: const WidgetStatePropertyAll(17),
  );

  return ThemeData(
    useMaterial3: true,
    brightness: brightness,
    fontFamily: fontFamily,
    colorScheme: colorScheme,
    scaffoldBackgroundColor: palette.background,
    canvasColor: palette.background,
    cardColor: palette.secondBackground,
    dividerColor: palette.separator,
    disabledColor: palette.disabledText,
    splashFactory: NoSplash.splashFactory,
    splashColor: Colors.transparent,
    highlightColor: Colors.transparent,
    hoverColor: palette.rowHovered,
    focusColor: highlight.withValues(alpha: 0.16),
    visualDensity: VisualDensity.standard,
    textTheme: textTheme,
    primaryTextTheme: textTheme,
    iconTheme: IconThemeData(color: text, size: 20),
    primaryIconTheme: IconThemeData(color: text, size: 20),
    cardTheme: CardThemeData(
      color: palette.secondBackground,
      surfaceTintColor: Colors.transparent,
      shadowColor: Colors.transparent,
      elevation: 0,
      margin: EdgeInsets.zero,
      clipBehavior: Clip.antiAlias,
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(CutefishMetrics.bigRadius)),
    ),
    dividerTheme: DividerThemeData(color: palette.separator, thickness: 1, space: 1),
    filledButtonTheme: FilledButtonThemeData(style: prominentButton),
    elevatedButtonTheme: ElevatedButtonThemeData(style: prominentButton),
    outlinedButtonTheme: OutlinedButtonThemeData(
      style: ButtonStyle(
        backgroundColor: WidgetStateProperty.resolveWith((states) {
          if (states.contains(WidgetState.pressed)) {
            return text.withValues(alpha: 0.12);
          }
          if (states.contains(WidgetState.hovered)) {
            return text.withValues(alpha: 0.06);
          }
          return Colors.transparent;
        }),
        foregroundColor: WidgetStateProperty.resolveWith((states) => states.contains(WidgetState.disabled) ? palette.disabledText : text),
        overlayColor: const WidgetStatePropertyAll(Colors.transparent),
        side: WidgetStatePropertyAll(BorderSide(color: text.withValues(alpha: palette.isDark ? 0.24 : 0.16))),
        minimumSize: const WidgetStatePropertyAll(Size(0, 34)),
        padding: const WidgetStatePropertyAll(EdgeInsets.symmetric(horizontal: 16, vertical: 8)),
        shape: WidgetStatePropertyAll(buttonShape),
        textStyle: WidgetStatePropertyAll(TextStyle(fontFamily: fontFamily, fontSize: 13, fontWeight: FontWeight.w500)),
        iconSize: const WidgetStatePropertyAll(17),
      ),
    ),
    textButtonTheme: TextButtonThemeData(style: regularButton),
    iconButtonTheme: IconButtonThemeData(
      style: ButtonStyle(
        foregroundColor: WidgetStateProperty.resolveWith((states) => states.contains(WidgetState.disabled) ? palette.disabledText : text),
        overlayColor: WidgetStateProperty.resolveWith((states) {
          if (states.contains(WidgetState.pressed)) {
            return text.withValues(alpha: 0.12);
          }
          if (states.contains(WidgetState.hovered)) {
            return text.withValues(alpha: 0.07);
          }
          return Colors.transparent;
        }),
        iconSize: const WidgetStatePropertyAll(19),
        minimumSize: const WidgetStatePropertyAll(Size(32, 32)),
        padding: const WidgetStatePropertyAll(EdgeInsets.all(6)),
        shape: const WidgetStatePropertyAll(CircleBorder()),
      ),
    ),
    inputDecorationTheme: InputDecorationThemeData(
      filled: true,
      fillColor: palette.alternateBackground,
      hintStyle: TextStyle(color: palette.disabledText, fontFamily: fontFamily, fontSize: 13),
      labelStyle: TextStyle(color: palette.disabledText, fontFamily: fontFamily, fontSize: 13),
      border: OutlineInputBorder(borderSide: BorderSide.none, borderRadius: _borderRadius),
      enabledBorder: OutlineInputBorder(borderSide: BorderSide.none, borderRadius: _borderRadius),
      focusedBorder: OutlineInputBorder(
        borderSide: BorderSide(color: highlight, width: 1.5),
        borderRadius: _borderRadius,
      ),
      errorBorder: OutlineInputBorder(
        borderSide: BorderSide(color: palette.destructive, width: 1),
        borderRadius: _borderRadius,
      ),
      focusedErrorBorder: OutlineInputBorder(
        borderSide: BorderSide(color: palette.destructive, width: 1.5),
        borderRadius: _borderRadius,
      ),
      contentPadding: const EdgeInsets.symmetric(vertical: 8, horizontal: 10),
      isDense: true,
    ),
    switchTheme: SwitchThemeData(
      thumbColor: const WidgetStatePropertyAll(Colors.white),
      trackColor: WidgetStateProperty.resolveWith((states) {
        if (states.contains(WidgetState.disabled)) {
          return text.withValues(alpha: 0.1);
        }
        return states.contains(WidgetState.selected) ? highlight : text.withValues(alpha: palette.isDark ? 0.3 : 0.2);
      }),
      trackOutlineColor: const WidgetStatePropertyAll(Colors.transparent),
      overlayColor: WidgetStateProperty.resolveWith(
        (states) => states.contains(WidgetState.pressed) ? text.withValues(alpha: 0.08) : Colors.transparent,
      ),
    ),
    checkboxTheme: CheckboxThemeData(
      fillColor: WidgetStateProperty.resolveWith((states) => states.contains(WidgetState.selected) ? highlight : Colors.transparent),
      checkColor: const WidgetStatePropertyAll(Colors.white),
      side: BorderSide(color: text.withValues(alpha: 0.45), width: 1.5),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(4)),
      materialTapTargetSize: MaterialTapTargetSize.shrinkWrap,
    ),
    radioTheme: RadioThemeData(
      fillColor: WidgetStateProperty.resolveWith((states) => states.contains(WidgetState.selected) ? highlight : palette.disabledText),
    ),
    progressIndicatorTheme: ProgressIndicatorThemeData(
      color: highlight,
      linearTrackColor: text.withValues(alpha: 0.1),
      circularTrackColor: Colors.transparent,
    ),
    popupMenuTheme: PopupMenuThemeData(
      color: palette.secondBackground,
      surfaceTintColor: Colors.transparent,
      shadowColor: Colors.black.withValues(alpha: 0.25),
      elevation: 12,
      textStyle: TextStyle(fontFamily: fontFamily, fontSize: 13, color: text),
      menuPadding: const EdgeInsets.symmetric(vertical: 5),
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(CutefishMetrics.windowRadius),
        side: BorderSide(color: palette.separator),
      ),
    ),
    dialogTheme: DialogThemeData(
      backgroundColor: palette.secondBackground,
      surfaceTintColor: Colors.transparent,
      shadowColor: Colors.black.withValues(alpha: 0.3),
      elevation: 16,
      insetPadding: const EdgeInsets.symmetric(horizontal: 40, vertical: 24),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(CutefishMetrics.windowRadius)),
      titleTextStyle: TextStyle(fontFamily: fontFamily, fontSize: 14, fontWeight: FontWeight.w700, color: text, height: 1.3),
      contentTextStyle: TextStyle(fontFamily: fontFamily, fontSize: 13, color: text.withValues(alpha: 0.85), height: 1.4),
      actionsPadding: const EdgeInsets.fromLTRB(16, 0, 16, 16),
    ),
    bottomSheetTheme: BottomSheetThemeData(
      backgroundColor: palette.background,
      modalBackgroundColor: palette.background,
      shape: const RoundedRectangleBorder(borderRadius: BorderRadius.vertical(top: Radius.circular(CutefishMetrics.hugeRadius))),
    ),
    snackBarTheme: SnackBarThemeData(
      behavior: SnackBarBehavior.floating,
      backgroundColor: palette.secondBackground,
      elevation: 8,
      contentTextStyle: TextStyle(fontFamily: fontFamily, fontSize: 13, color: text),
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(CutefishMetrics.mediumRadius),
        side: BorderSide(color: palette.separator),
      ),
      insetPadding: const EdgeInsets.all(16),
    ),
    tooltipTheme: TooltipThemeData(
      decoration: BoxDecoration(
        color: palette.secondBackground,
        borderRadius: BorderRadius.circular(CutefishMetrics.smallRadius),
        border: Border.all(color: palette.separator),
        boxShadow: [BoxShadow(color: Colors.black.withValues(alpha: 0.15), blurRadius: 12, offset: const Offset(0, 3))],
      ),
      textStyle: TextStyle(fontFamily: fontFamily, fontSize: 12, color: text),
      padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 5),
      waitDuration: const Duration(milliseconds: 500),
    ),
    scrollbarTheme: ScrollbarThemeData(
      thickness: const WidgetStatePropertyAll(6),
      radius: const Radius.circular(3),
      thumbColor: WidgetStatePropertyAll(palette.isDark ? const Color(0xFF8E8E8E) : const Color(0xFF999999)),
      crossAxisMargin: 2,
      mainAxisMargin: 2,
    ),
    listTileTheme: ListTileThemeData(
      contentPadding: const EdgeInsets.symmetric(horizontal: CutefishMetrics.cardPaddingH, vertical: 4),
      iconColor: text,
      textColor: text,
      minVerticalPadding: 8,
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(CutefishMetrics.mediumRadius)),
    ),
    appBarTheme: AppBarThemeData(
      backgroundColor: palette.background,
      foregroundColor: text,
      surfaceTintColor: Colors.transparent,
      elevation: 0,
      scrolledUnderElevation: 0,
      centerTitle: true,
      toolbarHeight: 48,
      titleTextStyle: TextStyle(fontFamily: fontFamily, fontSize: 14, fontWeight: FontWeight.w700, color: text),
      iconTheme: IconThemeData(color: text, size: 19),
      actionsIconTheme: IconThemeData(color: text, size: 19),
    ),
    navigationBarTheme: NavigationBarThemeData(
      backgroundColor: palette.sidebarBackground,
      surfaceTintColor: Colors.transparent,
      elevation: 0,
      indicatorColor: highlight,
      height: 62,
      iconTheme: WidgetStateProperty.resolveWith(
        (states) => IconThemeData(color: states.contains(WidgetState.selected) ? onHighlight : text, size: 22),
      ),
      labelTextStyle: WidgetStateProperty.resolveWith(
        (states) => TextStyle(
          fontFamily: fontFamily,
          fontSize: 11.5,
          fontWeight: states.contains(WidgetState.selected) ? FontWeight.w600 : FontWeight.w500,
          color: text,
        ),
      ),
    ),
    dropdownMenuTheme: DropdownMenuThemeData(
      textStyle: TextStyle(fontFamily: fontFamily, fontSize: 13, color: text),
      menuStyle: MenuStyle(
        backgroundColor: WidgetStatePropertyAll(palette.secondBackground),
        surfaceTintColor: const WidgetStatePropertyAll(Colors.transparent),
        shape: WidgetStatePropertyAll(RoundedRectangleBorder(borderRadius: BorderRadius.circular(CutefishMetrics.hugeRadius))),
      ),
    ),
  );
}

Future<void> updateSystemOverlayStyle(BuildContext context) async {
  final brightness = Theme.of(context).brightness;
  await updateSystemOverlayStyleWithBrightness(brightness);
}

Future<void> updateSystemOverlayStyleWithBrightness(Brightness brightness) async {
  if (checkPlatform([TargetPlatform.android])) {
    // See https://github.com/flutter/flutter/issues/90098
    final darkMode = brightness == Brightness.dark;
    final androidSdkInt = RefenaScope.defaultRef.read(deviceInfoProvider).androidSdkInt ?? 0;
    final bool edgeToEdge = androidSdkInt >= 29;

    SystemChrome.setEnabledSystemUIMode(SystemUiMode.edgeToEdge); // ignore: unawaited_futures

    SystemChrome.setSystemUIOverlayStyle(
      SystemUiOverlayStyle(
        statusBarColor: Colors.transparent,
        statusBarIconBrightness: brightness == Brightness.light ? Brightness.dark : Brightness.light,
        systemNavigationBarColor: edgeToEdge ? Colors.transparent : (darkMode ? Colors.black : Colors.white),
        systemNavigationBarContrastEnforced: false,
        systemNavigationBarIconBrightness: darkMode ? Brightness.light : Brightness.dark,
      ),
    );
  } else {
    SystemChrome.setSystemUIOverlayStyle(
      SystemUiOverlayStyle(
        statusBarBrightness: brightness, // iOS
        statusBarColor: Colors.transparent, // Not relevant to this issue
      ),
    );
  }
}

extension ThemeDataExt on ThemeData {
  /// This is the actual [cardColor] being used.
  Color get cardColorWithElevation {
    return cardColor;
  }
}

extension ColorSchemeExt on ColorScheme {
  Color get warning {
    return const Color(0xFFFEA042);
  }

  Color? get secondaryContainerIfDark {
    return brightness == Brightness.dark ? secondaryContainer : null;
  }

  Color? get onSecondaryContainerIfDark {
    return brightness == Brightness.dark ? onSecondaryContainer : null;
  }
}

extension InputDecorationThemeExt on InputDecorationThemeData {
  BorderRadius get borderRadius => _borderRadius;
}

/// A remote has no pointer, so the subtle default focus highlight is the only hint of where the user is.
/// The ring is drawn outside the focused element, so one color contrasts with the page behind every element.
BorderSide tvFocusRing(ColorScheme colorScheme) {
  return BorderSide(color: colorScheme.onSurface, width: 2, strokeAlign: BorderSide.strokeAlignOutside);
}

ThemeData _withFocusRing(ThemeData theme) {
  final ring = tvFocusRing(theme.colorScheme);

  ButtonStyle withRing(ButtonStyle? style) {
    final side = style?.side;
    return (style ?? const ButtonStyle()).copyWith(
      side: WidgetStateProperty.resolveWith((states) => states.contains(WidgetState.focused) ? ring : side?.resolve(states)),
    );
  }

  return theme.copyWith(
    elevatedButtonTheme: ElevatedButtonThemeData(style: withRing(theme.elevatedButtonTheme.style)),
    filledButtonTheme: FilledButtonThemeData(style: withRing(theme.filledButtonTheme.style)),
    outlinedButtonTheme: OutlinedButtonThemeData(style: withRing(theme.outlinedButtonTheme.style)),
    textButtonTheme: TextButtonThemeData(style: withRing(theme.textButtonTheme.style)),
    iconButtonTheme: IconButtonThemeData(style: withRing(theme.iconButtonTheme.style)),
  );
}

ThemeData _getYaruTheme(Brightness brightness) {
  final baseTheme = brightness == Brightness.light ? yaru.yaruLight : yaru.yaruDark;
  final colorScheme = baseTheme.colorScheme;

  final lightInputBorder = OutlineInputBorder(
    borderSide: BorderSide(color: colorScheme.secondaryContainer),
    borderRadius: _borderRadius,
  );

  final darkInputBorder = OutlineInputBorder(
    borderSide: BorderSide(color: colorScheme.secondaryContainer),
    borderRadius: _borderRadius,
  );

  return baseTheme.copyWith(
    // same density on all platforms so desktop matches mobile (defaults to compact on desktop)
    visualDensity: VisualDensity.standard,
    navigationBarTheme: colorScheme.brightness == Brightness.dark
        ? NavigationBarThemeData(
            iconTheme: WidgetStateProperty.all(const IconThemeData(color: Colors.white)),
          )
        : null,
    inputDecorationTheme: InputDecorationTheme(
      filled: true,
      fillColor: colorScheme.secondaryContainer,
      border: colorScheme.brightness == Brightness.light ? lightInputBorder : darkInputBorder,
      focusedBorder: colorScheme.brightness == Brightness.light ? lightInputBorder : darkInputBorder,
      enabledBorder: colorScheme.brightness == Brightness.light ? lightInputBorder : darkInputBorder,
      contentPadding: const EdgeInsets.symmetric(vertical: 0, horizontal: 10),
    ),
    elevatedButtonTheme: ElevatedButtonThemeData(
      style: ElevatedButton.styleFrom(
        foregroundColor: colorScheme.brightness == Brightness.dark ? Colors.white : null,
        padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
      ),
    ),
    textButtonTheme: TextButtonThemeData(
      style: TextButton.styleFrom(
        padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
      ),
    ),
  );
}

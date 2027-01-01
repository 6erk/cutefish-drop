# AGENTS.md

Drop is a Cutefish desktop file-transfer app. The UI and app logic are C++20, drawn with Skia
through the Cutefish Toolkit (`cutefish-toolkit`). The LocalSend-compatible protocol lives in a
Rust static library linked into the binary. Flutter and Dart are not used.

## Repository layout

| Path                  | What it is                                                                                   |
|-----------------------|----------------------------------------------------------------------------------------------|
| `src/`                | C++20 app: window, views, dialogs, settings, i18n, notifications, D-Bus, tray.               |
| `packages/drop-engine/` | Rust crate `drop-engine` (`staticlib`): C ABI JSON command/event bridge over `packages/core`. |
| `packages/core/`      | Rust crate `localsend`: protocol, HTTP server/client, crypto, multicast, discovery.          |
| `cli/`, `server/`     | Upstream Rust CLI client and WebRTC signaling server.                                        |
| `data/i18n/`          | Locale JSON files (59 locales). `en.json` is embedded at build time.                         |
| `data/icons/`         | Drop app icons, orbit logo and small white logo.                                             |
| `data/cutefish-drop.desktop` | Desktop entry (`Exec=cutefish-drop %F`).                                              |
| `data/org.cutefish.Drop.service.in` | D-Bus activation service template, configured by CMake.                             |
| `CMakeLists.txt`      | Builds the engine with cargo, embeds `en.json`, builds and installs `cutefish-drop`.         |

The Cargo workspace is rooted at the repository root (`packages/core`, `packages/drop-engine`,
`cli`, `server`); profiles live only in the root `Cargo.toml`.

## Build

Requirements: C++20 compiler, CMake >= 3.16, Ninja (or Make), Rust toolchain from
`rust-toolchain.toml`, and Cutefish Toolkit installed with a CMake package config
(`find_package(CutefishToolkit REQUIRED)`, target `Cutefish::Toolkit`). On Debian/Ubuntu the
toolkit dependencies are listed in `cutefish-toolkit/README.md`.

```bash
export PATH="$HOME/.cargo/bin:$PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/usr
cmake --build build
```

The binary is `build/cutefish-drop`. `cmake --install build --prefix /usr` installs the binary,
`share/cutefish-drop/{i18n,icons}`, hicolor icons, the desktop entry and the D-Bus service.

The `cutefish-drop` target depends on a custom command that runs
`cargo build -p drop-engine --release` and links `target/release/libdrop_engine.a`. Do not add
Flutter, Dart or pub files.

Engine-only checks:

```bash
cargo build -p drop-engine --release
cargo test -p localsend --features full   # run in packages/core; features full is required
```

## Runtime layout

`src/main.cpp` creates a `cutefish::ui::Application` (Wayland on the desktop, `Platform::Headless`
when `DROP_HEADLESS` is set), the `ui::Window`, and one `drop::DropApp`. `DropApp` owns all state
and wires the engine, settings, notifications, tray, D-Bus and dialogs.

- `src/root_view.{h,cpp}` — one custom `View` that paints the whole content area. It records
  draw ops (rounded rects, ellipses, lines, progress bars, orbit logo, spinner, rotated orbit
  and refresh shapes) plus hit regions and places pooled `Label`, `Icon` and persistent
  `TextField` children. `Painter` has no text API: all text goes through pooled labels. Page
  builders cover Receive, Send, Settings, History, receive request/progress, send progress and
  WebShare/WebReceive. History and WebShare/WebReceive are full-window pushed pages with a
  48 px back-arrow AppBar; a `WindowHeader` child sits on top for Cutefish window controls on
  the other pages. Scrolling uses the toolkit `Scroller` as `Scroller::Target` (wheel and
  touchpad, no elastic overscroll), so it matches the compositor and system input settings
  including natural scrolling; menus use the toolkit `Menu` drop-downs.
- `src/drop_app.{h,cpp}` — app state machine: selection, send modes (single, multiple, link),
  sends/receives, web share pending requests, history, settings toggles, engine event handling,
  toasts, tray `StatusItem` + popup menu, incoming notifications and single-instance D-Bus.
- `src/engine.{h,cpp}` — thin C ABI wrapper around `drop_engine_command`/`drop_engine_poll`.
  Commands and events are JSON objects carried as strings; the engine runs its own Tokio
  runtime and is polled from the app event loop.
- `src/settings.{h,cpp}` — JSON settings at `cutefish::base::paths::configHome() +
  "/cutefish-drop/settings.json"` (override with `DROP_CONFIG_DIR`). Holds alias, port, protocol,
  quick-save mode, receive PIN, destination, toggles, TLS identity, favorites and history (max 30).
- `src/notifications.{h,cpp}` — `org.freedesktop.Notifications` incoming request banners with
  Accept/Decline, plus the Cutefish `org.cutefish.Notification` quiet-mode check. When a banner
  cannot be shown the main window is raised instead.
- `src/dialogs.{h,cpp}` — `DialogWindow` helpers for text prompts, confirm dialogs and message dialogs.
- `src/theme.h` — Cutefish dark/light palette and colour modes (`system`, `drop`, `oled`);
  `DropApp` follows the toolkit `Theme::changed()` and `Application::languageChanged` signals.
  Natural scrolling is applied by the compositor/libinput at device level; the app consumes the
  toolkit's event direction through `Scroller`.
- `src/i18n.{h,cpp}` — loads the embedded English table and locale JSON from
  `DROP_DATA_DIR/i18n`, `DROP_SOURCE_DATA_DIR/i18n`, the executable directory or
  `/usr/share/cutefish-drop/i18n`; resolves `@:` references, `{placeholders}` and `.one/.other`.
- `src/model.{h,cpp}` — path/URI helpers, formatting, local addresses, file-type glyphs, UUIDs.
- `src/icons.{h,cpp}`, `src/theme.h` — vector glyph painter and Cutefish dark/light palette.

Desktop integration that must stay:

- Incoming requests: notification with Accept/Decline actions; quiet mode falls back to the window.
- Drag and drop: `text/uri-list` drops work on any main page (and over History / share-via-link), and
  switch to the Send page after the drop.
- "Send via Drop": `cutefish-drop <paths...>` from the file manager, the desktop `Exec` line, the
  single-instance D-Bus method `org.cutefish.Drop.open(as paths, s activationToken)` and
  `org.cutefish.Application.cutefish_drop.Launch`; activation uses `org.cutefish.WindowDebug1`.
- Background receiving: close hides to the tray when `minimizeToTray` is on; left click toggles
  the window, right click opens Open/Quit.

## Test helpers and environment

Headless runs need no display, D-Bus or session:

```bash
DROP_HEADLESS=1 DROP_CONFIG_DIR=/tmp/drop-cfg DROP_RUNTIME_DIR=/tmp/drop-run ./build/cutefish-drop
```

`DROP_CONFIG_DIR` isolates `settings.json`; `DROP_RUNTIME_DIR` isolates temporary files (defaults
to the user runtime directory, falling back to `/tmp/cutefish-drop-<uid>`). Protocol tests live
in `packages/core`.

<div align="center">

<img src="data/icons/cutefish-drop-256.png" alt="Drop app icon" width="128">

# Drop

A local file transfer app for Cutefish Desktop. Send files, folders and messages to nearby devices without an account, a cable or an internet connection.

</div>

- [Features](#features)
- [Installation](#installation)
- [Build from source](#build-from-source)
- [Credits and license](#credits-and-license)

<img src="screenshots/drop.png" alt="Drop on the Cutefish desktop, on the Receive tab" width="920">

Drop is the Cutefish fork of [LocalSend](https://localsend.org). It keeps LocalSend's simple local-network protocol, so it can send to and receive from phones and computers running LocalSend or Drop, and gives the app the Cutefish look: the name Drop, a round orbit-ring logo that spins while receiving, Cutefish window controls and dark and light colours that follow the desktop.

No account, no cloud and no server: devices find each other on the same Wi-Fi or local network, and transfers are encrypted in transit.

## Features

- 📡 **Nearby devices** - Drop finds other devices on your network and shows them under Send and Receive. Pick a device, or let the other side pick you.
- 📤 **Send anything** - Send files, whole folders and text messages. Add files from the file manager or drag them onto the window; **Send via Drop** in the Cutefish file manager opens Drop with the selection ready.
- 🖼️ **Drag from notifications** - Drag an image out of a Cutefish notification or the notification centre, such as a screenshot, and drop it straight into Drop. It joins the Send list as a file.
- 📥 **Receive** - Receive files into your Downloads folder or a folder you choose, with quick save, PIN and auto finish, and a link to receive in a browser over the local network.
- 🔗 **Receive or share via link** - A full-window page with the browser links, copy, QR and large URL buttons, and switches for encryption, automatic accept and a PIN.
- 🕘 **History** - A full history page with open folder, clear history, per-entry open / show in folder / information / delete actions, and the same menu style as the old app.
- ⚙️ **Complete settings** - General, Receive, Send, Network and Other sections in Cutefish cards: theme, colour, language, autostart, tray, animations, quick save, PIN, save folder, auto finish, history, checksums, server controls, device name and type, port, network filter, discovery timeout, encryption, multicast address, changelog and about.
- 🪟 **Cutefish look** - A clean dark or light interface that follows the desktop: system theme, accent colour, fonts, language, window controls and scrolling (including natural scrolling through the toolkit scroller). The round orbit-ring logo appears in the window, dock, menu and notifications, and the app name **Drop** is used everywhere.
- 🖥️ **Stays out of the way** - Runs in the system tray. Close the window and Drop keeps receiving in the background.
- 🌍 **Translated** - All the languages of LocalSend, with Drop's own name and strings translated.
- 🤝 **Works with LocalSend** - Compatible with LocalSend apps on Android, iOS, Windows, macOS and Linux.

## Installation

Drop is made for the [Cuterfish desktop](https://github.com/6erk/cuterfish). It is a native C++20 app drawn with Skia through the Cutefish Toolkit, and it is installed as `cutefish-drop`: the binary in `/usr/bin/cutefish-drop`, data in `/usr/share/cutefish-drop`, the desktop entry as `cutefish-drop.desktop`, the icons in the hicolor theme and the D-Bus service `org.cutefish.Drop.service`.

On Debian 13 x86_64 the Cuterfish installer provides the pre-built `cutefish-drop` package (`prebuilt/debian13/cutefish-drop_1.0.0_amd64.deb`), or install `drop` as a feature with `./install.sh --features drop`.

To build and install Drop on a Cutefish desktop, see [Build from source](#build-from-source), then install into `/usr`:

```sh
git clone https://github.com/6erk/cutefish-drop.git
cd cutefish-drop
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/usr
cmake --build build
sudo cmake --install build --prefix /usr
```

The install step also adds the D-Bus activation service `org.cutefish.Drop`. A second start (for example from **Send via Drop**) forwards its paths to the running window instead of opening a new process.

## Build from source

You need the [Cutefish Toolkit](https://github.com/cutefishos/cutefish-toolkit) (built and installed with its CMake package config, `find_package(CutefishToolkit)`), the [Rust toolchain](https://www.rust-lang.org/tools/install) pinned by `rust-toolchain.toml`, a C++20 compiler, CMake and Ninja.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/usr
cmake --build build
./build/cutefish-drop
```

The C++ app code lives in `src/`; the LocalSend protocol runs in the Rust crate `packages/drop-engine`, linked as a static library, on top of `packages/core`. To run without a display or D-Bus session, set `DROP_HEADLESS=1` (see `AGENTS.md` for the test environment variables).

## Credits and license

Drop is a fork of [LocalSend](https://github.com/localsend/localsend) by the LocalSend team and contributors, used under the Apache License 2.0. All credit for the local transfer protocol, the Rust server core and the original app goes to them. Drop adds the Cutefish desktop integration, the Cutefish look, the Drop name and identity, the round orbit-ring logo, notification drag and drop and the file manager integration, maintained as part of [Cuterfish](https://github.com/6erk/cuterfish).

License: Apache-2.0, see [LICENSE](LICENSE).

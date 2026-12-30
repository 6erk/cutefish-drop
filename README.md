<div align="center">

<img src="app/assets/img/logo-app-256.png" alt="Drop app icon" width="128">

# Drop

A local file transfer app for Cutefish Desktop. Send files, folders and messages to nearby devices without an account, a cable or an internet connection.

</div>

- [Features](#features)
- [Screenshots](#screenshots)
- [Installation](#installation)
- [Build from source](#build-from-source)
- [Credits and license](#credits-and-license)

<img src="screenshots/drop.png" alt="Drop on the Cutefish desktop, on the Receive tab" width="920">

Drop is the Cutefish fork of [LocalSend](https://localsend.org). It keeps LocalSend's simple local-network protocol, so it can send to and receive from phones and computers running LocalSend or Drop, and gives the app the Cutefish look: the name Drop, a round orbit-ring logo, Cutefish window controls and dark and light colours that follow the desktop.

No account, no cloud and no server: devices find each other on the same Wi-Fi or local network, and transfers are encrypted in transit.

## Features

- 📡 **Nearby devices** - Drop finds other devices on your network and shows them under Send and Receive. Pick a device, or let the other side pick you.
- 📤 **Send anything** - Send files, whole folders and text messages. Add files from the file manager or drag them onto the window; **Send via Drop** in the Cutefish file manager opens Drop with the selection ready.
- 🖼️ **Drag from notifications** - Drag an image out of a Cutefish notification or the notification centre, such as a screenshot, and drop it straight into Drop. It joins the Send list as a file.
- 📥 **Receive** - Receive files into your Downloads folder or a folder you choose, with quick save and a link to receive over the local network.
- 🪟 **Cutefish look** - A clean dark or light interface that follows the Cutefish desktop, the round orbit-ring logo in the title bar, dock, menu and notifications, and the app name **Drop** everywhere.
- 🖥️ **Stays out of the way** - Runs in the system tray. Close the window and Drop keeps receiving in the background.
- 🌍 **Translated** - All the languages of LocalSend, with Drop's own name and strings translated.
- 🤝 **Works with LocalSend** - Compatible with LocalSend apps on Android, iOS, Windows, macOS and Linux.

<img src="app/assets/img/logo-app-256.png" alt="Drop orbit-ring logo" width="64">

## Screenshots

<img src="screenshots/drop.png" alt="Drop Receive tab on Cutefish, with the new round logo" width="920">

## Installation

Drop is made for the [Cuterfish desktop](https://github.com/6erk/cuterfish). On Cuterfish it is installed as `cutefish-drop`: the bundle lives in `/usr/lib/cutefish-drop`, `/usr/bin/cutefish-drop` starts it, the desktop entry is `cutefish-drop.desktop`, and the icon is in the hicolor theme.

To build and install Drop from this repository on a Cutefish desktop, see [Build from source](#build-from-source) and copy the release bundle into `/usr/lib/cutefish-drop`:

```sh
git clone https://github.com/6erk/cutefish-drop.git
cd cutefish-drop
flutter build linux --release
sudo rm -rf /usr/lib/cutefish-drop
sudo cp -a build/linux/x64/release/bundle /usr/lib/cutefish-drop
sudo ln -sfn /usr/lib/cutefish-drop/cutefish-drop /usr/bin/cutefish-drop
```

Also add the launcher and icon:

```sh
sudo tee /usr/share/applications/cutefish-drop.desktop >/dev/null <<'EOF'
[Desktop Entry]
Type=Application
Name=Drop
Comment=Send files to nearby devices
Exec=cutefish-drop
Icon=cutefish-drop
Terminal=false
Categories=Utility;Network;
StartupWMClass=org.cutefish.drop
EOF
sudo install -Dm644 app/assets/img/logo-app-512.png /usr/share/icons/hicolor/512x512/apps/cutefish-drop.png
```

## Build from source

You need the [Flutter SDK](https://flutter.dev) (version in [`.fvmrc`](.fvmrc)) and the [Rust toolchain](https://www.rust-lang.org/tools/install). On Linux you also need the Flutter desktop build tools (`clang`, `cmake`, `ninja-build`, `pkg-config`, `libgtk-3-dev`) and the Rust toolchain. `fvm` is optional: after installing it, use `fvm flutter` instead of `flutter`.

```sh
flutter pub get
flutter build linux --release
```

The release bundle is in `build/linux/x64/release/bundle/`. For development, run `flutter run -d linux`. The project layout is the same as upstream LocalSend: `app/` is the Flutter app, `cli/` the command line client, `server/` the Rust server core, and `packages/` shared Dart packages.

## Credits and license

Drop is a fork of [LocalSend](https://github.com/localsend/localsend) by the LocalSend team and contributors, used under the Apache License 2.0. All credit for the local transfer protocol, the server and the original app goes to them. Drop adds the Cutefish desktop integration, the Cutefish look, the Drop name and identity, the round orbit-ring logo, notification drag and drop and the file manager integration, maintained as part of [Cuterfish](https://github.com/6erk/cuterfish).

License: Apache-2.0, see [LICENSE](LICENSE).

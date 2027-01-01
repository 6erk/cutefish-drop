# Contributing

Drop is the Cutefish fork of LocalSend. The app is C++20 with Skia through the Cutefish Toolkit;
the protocol runs in the Rust crate `packages/drop-engine` on top of `packages/core`.

## Build and check

```bash
export PATH="$HOME/.cargo/bin:$PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/usr
cmake --build build
```

Engine and protocol checks:

```bash
cargo build -p drop-engine --release
cd packages/core && cargo test --features full
```

See `AGENTS.md` for the source layout, runtime architecture and desktop integration that must
stay intact (notifications with Accept/Decline, "Send via Drop" in Files, background receive).

## Translations

Locale files are in `data/i18n/*.json`. Add new keys to `en.json` and the other locales; `en.json`
is embedded as the fallback table. Strings use `{placeholder}` names and `.one`/`.other` plural
forms.

## Pull requests

Keep changes focused. Do not add Flutter or Dart code. Test on a Cutefish desktop for UI changes
and keep the Cutefish look and the orbit-ring Drop logo.

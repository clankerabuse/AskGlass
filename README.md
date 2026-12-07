# GlassAsk

Circle-to-ask for [Omarchy](https://omarchy.org) and KDE Plasma: hit a hotkey, freeze the screen, circle what matters, type one line, and get an answer from **your** API keys.

Inspired by Pixel’s circle-to-search flow — not Sign in with ChatGPT.

## Features

- `Super + Shift + Print` opens a fullscreen frozen overlay
- Freehand lasso, or click to snap to a detected object / image / text block
- Highlighter mode: drag across text, get the text (Tesseract OCR, dark mode aware)
- Single-line ask bar; streamed vision answers with text + image context
- Providers: **Cursor (subscription sign-in)**, OpenAI/ChatGPT OAuth or API key, Anthropic, Gemini, OpenRouter, OpenCode, custom
- Keys / OAuth tokens in Secret Service; Omarchy theme accent + Hyprland rounding
- Tray daemon + CLI

## Requirements

Omarchy / Hyprland with `grim`, or KDE Plasma with `spectacle` (installed by
default on Plasma), plus Qt 6, `layer-shell-qt`, `libsecret`, OpenCV 5
(`opencv`, including the contrib `saliency`, `ximgproc`, and `geometry`
modules), and Tesseract + Leptonica (with `tessdata` installed) for OCR.

On Arch/Omarchy, `./bin/build` verifies these and reports every missing package
at once; `./bin/install` installs them with pacman before building.

## Build

```sh
./bin/build
./bin/test
./build/glassask          # tray daemon
./build/glassask circle   # overlay
./build/glassask settings
./build/glassask check --json
```

## Install

`./bin/install` builds the pacman package and installs it system-wide, so
`pacman -Q glassask` tracks it like any other package:

```sh
./bin/install            # installs missing build deps, then builds, tests, installs
```

It installs `glassask`, `glassask-install-bind`, the desktop entry, the icon,
and the Node helpers under `/usr`, then adds the hotkey to the **invoking
user's** Hyprland config. Re-run it to upgrade; remove with:

```sh
pacman -Rns glassask
```

To build the package without installing it:

```sh
cd pkgbuild && makepkg -f   # writes glassask-<version>-<rel>-x86_64.pkg.tar.zst
```

## Hotkey

GlassAsk's default binding is **`SUPER + SHIFT + PRINT`** — `./bin/install` wires it
up for you, and you can re-run it on its own any time:

```sh
./bin/install-bind          # idempotent; refuses to clobber an existing bind
./bin/install-bind --force  # add ours even if that key is already taken
```

It appends this line to `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + SHIFT + PRINT", "GlassAsk", "glassask circle")
```

(`SUPER + PRINT` stays Omarchy’s color picker.) Point the key somewhere else by
editing that line; `install-bind` will not touch an existing GlassAsk bind.

On KDE Plasma, bind it under **System Settings → Keyboard → Shortcuts → Add New
→ Command or Script**: command `glassask circle`, shortcut `Super+Shift+Print`.

## Use it

1. Start GlassAsk once (app launcher or `glassask`) so the tray daemon is running.
2. Open **Settings**, pick a provider, paste an API key, choose a vision-capable model.
3. Press your bind (or tray → Circle to ask).
4. Drag a circle around the subject. Type a question. Enter.
5. Escape dismisses. Copy from the answer panel when done.

No lasso means the whole monitor is sent.

## Shortcuts

| Key | Action |
| --- | --- |
| Draw | Circle a region |
| Enter | Ask |
| Esc | Dismiss |
| ? | Help overlay |

## Architecture

`src/backend.cpp` owns the overlay session. `src/capture.cpp` uses `grim` + `hyprctl` on Hyprland and `spectacle` on KDE Plasma. `src/lasso.cpp` crops the path. `src/provider.cpp` talks to each API. QML is the overlay and settings only.

## License

MIT. Provider trademarks belong to their owners. Theme/translator scaffolding follows Omacut/Monologue (MIT).

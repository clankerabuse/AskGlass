# GlassAsk

Circle-to-ask for [Omarchy](https://omarchy.org): hit a hotkey, freeze the screen, circle what matters, type one line, and get an answer from **your** API keys.

Inspired by Pixel’s circle-to-search flow — not Sign in with ChatGPT.

## Features

- `Super + Shift + Print` opens a fullscreen frozen overlay
- Freehand lasso, or click to snap to a detected object / image / text block
  (window snap is Hyprland-only; KDE snaps to images and objects)
- Highlighter mode: drag across text, get the text (Tesseract OCR, dark mode aware)
- Single-line ask bar; streamed vision answers with text + image context
- Providers: **Cursor (subscription sign-in)**, OpenAI/ChatGPT OAuth or API key, Anthropic, Gemini, OpenRouter, OpenCode, custom
- Keys / OAuth tokens in Secret Service; follows the Omarchy theme or KDE color scheme
- Tray daemon + CLI

## Requirements

GlassAsk runs on **Omarchy / Hyprland** and **KDE Plasma 6 (Wayland)**.

- Hyprland: `grim`
- KDE Plasma 6: `spectacle`, `xdg-desktop-portal-kde`, and `layer-shell-qt`
  (KWin supports layer shell). KWallet provides the Secret Service; the first
  time you save a key Plasma prompts you to create a wallet — that's expected.
- Both: Qt 6, `layer-shell-qt`, `libsecret`, OpenCV
  (`opencv_saliency`, `opencv_ximgproc`, `opencv_geometry`), and Tesseract +
  Leptonica (with `tessdata` installed) for OCR.

X11 and Plasma 5 are not supported.

## Build

```sh
./bin/build
./bin/test
./build/glassask          # tray daemon
./build/glassask circle   # overlay
./build/glassask settings
./build/glassask check --json
```

Or use the convenience launcher, which builds first if needed:

```sh
./start.sh                # tray daemon
./start.sh circle         # overlay
./start.sh settings       # settings
```

Install into the launcher:

```sh
./bin/install
```

## Hotkey

GlassAsk's default binding is **`SUPER + SHIFT + PRINT`** — `./bin/install` wires it
up for you, and you can re-run it on its own any time:

```sh
./bin/install-bind          # idempotent; refuses to clobber an existing bind
./bin/install-bind --force  # add ours even if that key is already taken
```

On Hyprland it appends this line to `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + SHIFT + PRINT", "GlassAsk", "glassask circle")
```

(`SUPER + PRINT` stays Omarchy’s color picker.) Point the key somewhere else by
editing that line; `install-bind` will not touch an existing GlassAsk bind.

On KDE Plasma, `install-bind` installs and enables a small KWin script that calls
the running daemon over D-Bus (`org.glassask`). KWin loads new scripts at
startup, so if the shortcut doesn't work immediately, log out and back in. You
can always set it manually: **System Settings → Shortcuts → Add New → Command or
Script**, enter `glassask circle`, and assign `Meta+Shift+Print`. If the key is
already taken, Plasma shows the shortcut as unbound there.

## Use it

1. Start GlassAsk once (app launcher or `glassask`) so the tray daemon is running.
2. Open **Settings**, pick a provider, paste an API key, choose a vision-capable model.
3. Press your bind (or tray → Circle to ask).
4. Drag a circle around the subject. Type a question. Enter.
5. Escape dismisses. Copy from the answer panel when done.

No lasso means the whole monitor is sent.

## Platform notes

- **KDE Plasma 6 (Wayland):** screen capture uses Spectacle's fullscreen shot and
  crops to the monitor under the pointer. Mixed-DPI multi-monitor setups can crop
  off when screens use different scale factors; equal scales are fine.
- **Window snap is Hyprland-only.** On KDE, click-to-snap still finds images,
  text blocks, and objects with OpenCV; clicking empty desktop just reports that
  nothing was detected.
- No X11 or Plasma 5 support.

## Shortcuts

| Key | Action |
| --- | --- |
| Draw | Circle a region |
| Enter | Ask |
| Esc | Dismiss |
| ? | Help overlay |

## Architecture

`src/backend.cpp` owns the overlay session. `src/capture.cpp` uses `grim` + `hyprctl` on Hyprland and Spectacle on KDE. `src/lasso.cpp` crops the path. `src/provider.cpp` talks to each API. QML is the overlay and settings only.

## License

MIT. Provider trademarks belong to their owners. Theme/translator scaffolding follows Omacut/Monologue (MIT).

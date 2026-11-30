# GlassAsk

Circle-to-ask for [Omarchy](https://omarchy.org): hit a hotkey, freeze the screen, circle what matters, type one line, and get an answer from **your** API keys.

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

Omarchy / Hyprland with `grim`, Qt 6, `layer-shell-qt`, `libsecret`, OpenCV
(`opencv_saliency`, `opencv_ximgproc`, `opencv_geometry`), and Tesseract +
Leptonica (with `tessdata` installed) for OCR.

## Build

```sh
./bin/build
./bin/test
./build/glassask          # tray daemon
./build/glassask circle   # overlay
./build/glassask settings
./build/glassask check --json
```

Install into the launcher:

```sh
./bin/install
```

## Hyprland bind

```lua
o.bind("SUPER + SHIFT + PRINT", "GlassAsk", "glassask circle")
```

(`SUPER + PRINT` stays Omarchy’s color picker.)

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

`src/backend.cpp` owns the overlay session. `src/capture.cpp` uses `grim` + `hyprctl`. `src/lasso.cpp` crops the path. `src/provider.cpp` talks to each API. QML is the overlay and settings only.

## License

MIT. Provider trademarks belong to their owners. Theme/translator scaffolding follows Omacut/Monologue (MIT).

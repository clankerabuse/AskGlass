# AskGlass

Text extractor, image searcher, and model asker for
[Omarchy](https://omarchy.org) and KDE Plasma: hit a hotkey, freeze the screen,
select what matters, then ask about it, copy the text, or send it to Google Lens
in your default browser.

Inspired by Pixel’s circle-to-search flow, with a classic screenshot box
selection.

## Features

- `Super + Shift + Print` opens a fullscreen frozen overlay
- Drag an axis-aligned box to crop exactly that region, or click to snap to a
  detected object / image / text block (window snap is Hyprland-only; KDE snaps
  to images and objects)
- Highlighter mode: drag a box across text, get the text (Tesseract OCR, dark
  mode aware)
- **Ask** — type a question under the actions and send the selection plus your
  prompt to the configured provider (OpenAI, Anthropic, Gemini, OpenRouter,
  OpenCode, or a custom OpenAI-compatible endpoint)
- **Search Image** opens a local launcher page in your browser, which uploads
  the selection to Google Lens and shows the reverse-image-search results
- **Extract Text** runs OCR on any selection; **Copy Image** keeps media local
- Tray daemon + CLI
- Follows the Omarchy theme or KDE color scheme

## Requirements

AskGlass runs on **Omarchy / Hyprland** and **KDE Plasma 6 (Wayland)**.

- Hyprland: `grim`
- KDE Plasma 6: `spectacle`, `xdg-desktop-portal-kde`, and `layer-shell-qt`
  (KWin supports layer shell)
- Both: Qt 6, `layer-shell-qt`, `libsecret` (provider keys live in the Secret
  Service), OpenCV (`opencv_saliency`, `opencv_ximgproc`, `opencv_geometry`), and
  Tesseract + Leptonica (with `tessdata` installed) for OCR.
- Optional: Node.js for **Sign in with ChatGPT**; OpenCode can reuse the CLI
  login instead.

X11 and Plasma 5 are not supported.

## Build

```sh
./bin/build
./bin/test
./build/askglass          # tray daemon
./build/askglass circle   # overlay
./build/askglass check --json
```

Or use the convenience launcher, which builds first if needed:

```sh
./start.sh                # tray daemon
./start.sh circle         # overlay
```

Install into the launcher:

```sh
./bin/install
```

### If changes don't show up

AskGlass is single-instance. An older copy already running — for example the
installed `/usr/bin/askglass` started from the app menu — will keep receiving
the hotkey and overlay commands even if you rebuilt `build/askglass`. Quit it
from the tray menu first, then start the fresh build:

```sh
./start.sh
```

Or reinstall with `./bin/install` and relaunch from the app menu.

## Hotkey

AskGlass's default binding is **`SUPER + SHIFT + PRINT`** — `./bin/install` wires it
up for you, and you can re-run it on its own any time:

```sh
./bin/install-bind          # idempotent; refuses to clobber an existing bind
./bin/install-bind --force  # add ours even if that key is already taken
```

On Hyprland it appends this line to `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + SHIFT + PRINT", "AskGlass", "askglass circle")
```

(`SUPER + PRINT` stays Omarchy’s color picker.) Point the key somewhere else by
editing that line; `install-bind` will not touch an existing AskGlass bind.

On KDE Plasma, `install-bind` installs and enables a small KWin script that calls
the running daemon over D-Bus (`org.askglass`). KWin loads new scripts at
startup, so if the shortcut doesn't work immediately, log out and back in. You
can always set it manually: **System Settings → Shortcuts → Add New → Command or
Script**, enter `askglass circle`, and assign `Meta+Shift+Print`. If the key is
already taken, Plasma shows the shortcut as unbound there.

## Use it

1. Start AskGlass once (app launcher or `askglass`) so the tray daemon is running.
2. Press your bind (or tray → Box to search).
3. Drag a box around the subject, or click an object to snap to it.
4. Choose an action in the panel:
   - **Ask** — type a question in the field under the buttons. The selection
     (plus the highlighted text, when there is one) goes to the provider chosen
     in **Settings** (tray → Settings, or the gear in the panel).
   - **Search Image** — uploads the selection to Google Lens and opens the
     results in your browser. Enter does the same when the ask field is not
     focused.
   - **Extract Text** — reads the selection with Tesseract (or press `E`).
   - **Copy Image** — puts the selected image on the clipboard. Select text in
     the snippet or press `Ctrl+C` to copy extracted text.
5. Escape dismisses.

A press without a drag is a click-to-snap; a drag crops exactly the rectangle you
draw. Clicking empty desktop reports that nothing was detected.

For text-heavy screens, press `H` (or Tab) to switch to Highlight mode, drag
across the text, and copy the extracted snippet.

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
| Drag | Draw a box to crop |
| Click | Snap to the object / image / text block under the pointer |
| Enter | Ask when the field is focused, otherwise search the selection on Google Lens |
| E | Extract text from the selection |
| H / Tab | Toggle the text highlighter |
| Ctrl+C | Copy extracted text, otherwise the selection image |
| Esc | Dismiss |
| ? | Help overlay |

## Privacy

Screenshots stay in memory while the overlay is open. Nothing leaves the machine
until you choose **Search Image**, which uploads that one selection to Google
Lens, or send an **Ask**, which sends the selection and prompt to the provider
you configured. OCR and clipboard actions are local. Provider keys are stored in
the desktop Secret Service via libsecret. See
[docs/PRIVACY.md](docs/PRIVACY.md).

## Architecture

`src/backend.cpp` owns the overlay session. `src/capture.cpp` uses `grim` +
`hyprctl` on Hyprland and Spectacle on KDE. `src/lasso.cpp` crops the selected
rectangle. `src/detect.cpp` snaps clicks to objects, and `src/ocr.cpp` extracts
text. `src/imagesearch.cpp` performs the Google Lens upload.
`src/provider.cpp` streams asks to the configured model, and
`src/secrets.cpp` keeps keys in the Secret Service. QML is the overlay only.

## License

MIT. Provider trademarks belong to their owners. Theme/translator scaffolding
follows Omacut/Monologue (MIT).

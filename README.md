# GlassAsk

Text extractor and image searcher for [Omarchy](https://omarchy.org) and KDE
Plasma: hit a hotkey, freeze the screen, select what matters, then copy the text
or send the selection to Google Lens in your default browser.

Inspired by Pixel’s circle-to-search flow, with a classic screenshot box
selection.

## Features

- `Super + Shift + Print` opens a fullscreen frozen overlay
- Drag an axis-aligned box to crop exactly that region, or click to snap to a
  detected object / image / text block (window snap is Hyprland-only; KDE snaps
  to images and objects)
- Highlighter mode: drag a box across text, get the text (Tesseract OCR, dark
  mode aware)
- **Search Image** opens a local launcher page in your browser, which uploads
  the selection to Google Lens and shows the reverse-image-search results
- **Extract Text** runs OCR on any selection; **Copy Text** and **Copy Image**
  keep everything local
- Tray daemon + CLI
- Follows the Omarchy theme or KDE color scheme

## Requirements

GlassAsk runs on **Omarchy / Hyprland** and **KDE Plasma 6 (Wayland)**.

- Hyprland: `grim`
- KDE Plasma 6: `spectacle`, `xdg-desktop-portal-kde`, and `layer-shell-qt`
  (KWin supports layer shell)
- Both: Qt 6, `layer-shell-qt`, OpenCV
  (`opencv_saliency`, `opencv_ximgproc`, `opencv_geometry`), and Tesseract +
  Leptonica (with `tessdata` installed) for OCR.

X11 and Plasma 5 are not supported.

## Build

```sh
./bin/build
./bin/test
./build/glassask          # tray daemon
./build/glassask circle   # overlay
./build/glassask check --json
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

GlassAsk is single-instance. An older copy already running — for example the
installed `/usr/bin/glassask` started from the app menu — will keep receiving
the hotkey and overlay commands even if you rebuilt `build/glassask`. Quit it
from the tray menu first, then start the fresh build:

```sh
./start.sh
```

Or reinstall with `./bin/install` and relaunch from the app menu.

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
2. Press your bind (or tray → Box to search).
3. Drag a box around the subject, or click an object to snap to it.
4. Choose an action in the panel:
   - **Search Image** — uploads the selection to Google Lens and opens the
     results in your browser. Enter does the same.
   - **Extract Text** — reads the selection with Tesseract (or press `E`).
   - **Copy Text** / **Copy Image** — keep the result on your clipboard.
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
| Enter | Search the selection on Google Lens |
| E | Extract text from the selection |
| H / Tab | Toggle the text highlighter |
| Ctrl+C | Copy extracted text, otherwise the selection image |
| Esc | Dismiss |
| ? | Help overlay |

## Privacy

Screenshots stay in memory while the overlay is open. Nothing leaves the machine
until you choose **Search Image**, which uploads that one selection to Google
Lens so you can use reverse image search. OCR and clipboard actions are local.
See [docs/PRIVACY.md](docs/PRIVACY.md).

## AI code is parked

The previous LLM/provider integration is kept in the tree for later, but it is
not built or exposed. See [docs/AI-PARKED.md](docs/AI-PARKED.md) for the file
list and how to bring it back.

## Architecture

`src/backend.cpp` owns the overlay session. `src/capture.cpp` uses `grim` +
`hyprctl` on Hyprland and Spectacle on KDE. `src/lasso.cpp` crops the selected
rectangle. `src/detect.cpp` snaps clicks to objects, and `src/ocr.cpp` extracts
text. `src/imagesearch.cpp` performs the Google Lens upload. QML is the overlay
only.

## License

MIT. Provider trademarks belong to their owners. Theme/translator scaffolding
follows Omacut/Monologue (MIT).

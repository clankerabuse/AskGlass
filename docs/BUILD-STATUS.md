# Build status

Native Omarchy / KDE rewrite (`askglass` Qt Quick). Electron / Windows packaging
removed.

Verified locally:

- `./bin/build`
- `./bin/test` (offscreen, 43 tests)
- `./build/askglass check --json`

The AI provider, secret storage, and settings code is built again; the panel has
the Ask composer plus Search Image, Extract Text, and Copy Image actions.

# AI code is parked

AskGlass is now a text extractor / image searcher. The previous LLM and provider
integration was deliberately kept in the repository so it can be restored later,
but it is **not compiled, linked, or reachable from the UI**.

## What is parked

These files are still in the tree and retain their git history and any local
work-in-progress edits, but `askglass.pro` and `tests/askglass_tests.pro` no
longer list them:

- `src/provider.h` / `src/provider.cpp` — OpenAI, Anthropic, Gemini,
  OpenRouter, OpenCode and custom endpoint clients (streaming vision asks)
- `src/bridge.h` / `src/bridge.cpp` — NDJSON bridge that ran the Node helpers
- `src/opencodeauth.h` / `src/opencodeauth.cpp` — OpenCode CLI credential reader
- `src/secrets.h` / `src/secrets.cpp` — Secret Service API-key storage
- `src/settingsstore.h` / `src/settingsstore.cpp` — provider/model settings
- `src/SettingsWindow.qml` — provider sign-in and key UI
- `helpers/` — ChatGPT OAuth Node scripts
- The AI-specific test cases that used to live in `tests/askglass_tests.cpp`
  (provider list, OpenCode token parsing, settings round-trip) were removed from
  the active suite; the implementation files still contain the code they tested.

## How to bring it back

1. Add the parked sources back to `HEADERS` and `SOURCES` in `askglass.pro` and
   `tests/askglass_tests.pro`.
2. Re-add `libsecret-1` to `PKGCONFIG`.
3. Restore the provider/chat properties and methods in `src/backend.h` /
   `src/backend.cpp` (see the git history before this change), or keep the new
   search actions and add the AI actions alongside them.
4. Re-add `SettingsWindow.qml` to `src/resources.qrc` and instantiate it in
   `src/Main.qml`, then add the settings affordances back to
   `src/CircleOverlay.qml`.
5. Restore the AI test cases and run `./bin/test`.

The current build does not link `libsecret`, Node, or any AI provider SDK, so the
text extractor / image searcher stays dependency-light.

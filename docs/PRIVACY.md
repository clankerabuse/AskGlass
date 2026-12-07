# Privacy

AskGlass keeps screenshots in memory for the active selection session. Opening
the overlay, selecting a region, extracting text, and copying to the clipboard
are all local and upload nothing.

When you choose **Search Image** (or press Enter with the ask field unfocused),
AskGlass opens a small local launcher page in your default browser. That page
gives the selected image to Google Lens and follows the results redirect in the
browser, so the Lens session stays valid.

When you send an **Ask**, AskGlass sends the selected image (and the highlighted
text, when present) plus your prompt to the provider selected in Settings. The
request goes directly to that provider, using the endpoint and key you configured;
there is no AskGlass-owned cloud backend, telemetry, crash reporter, or automatic
update service.

Google's handling of the uploaded image is covered by Google's own privacy
policy, and each provider's policy covers an Ask. If you do not want the
selection to leave your machine, use **Extract Text** or **Copy Image** and skip
**Search Image** and **Ask**.

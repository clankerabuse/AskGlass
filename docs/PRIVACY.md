# Privacy

AskGlass keeps screenshots in memory for the active selection session. Opening
the overlay, selecting a region, extracting text, and copying to the clipboard
are all local and upload nothing.

When you choose **Search Image** (or press Enter in the overlay), AskGlass opens
a small local launcher page in your default browser. That page gives the selected
image to Google Lens and follows the results redirect in the browser, so the
Lens session stays valid. This is the only way the selection leaves your machine;
there is no telemetry, crash reporter, cloud backend, or automatic update service
owned by AskGlass.

Google's handling of the uploaded image is covered by Google's own privacy
policy. If you do not want the selection to leave your machine, use **Extract
Text** or **Copy Image** instead.

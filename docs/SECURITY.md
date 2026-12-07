# Security

- Screenshots stay in memory until you choose Search Image or send an Ask;
  nothing is uploaded while the overlay is open or a selection is being adjusted.
- Search Image opens a local launcher page in your default browser; the browser
  uploads only the selected rectangle to Google Lens. OCR and clipboard actions
  never touch the network.
- Ask sends the selected image and prompt directly to the provider configured in
  Settings. API keys are stored in the desktop Secret Service (libsecret), not in
  the settings file.
- The overlay uses the Wayland layer shell when available so input stays with
  AskGlass until Escape.
- Report issues in the project tracker. Do not paste private screenshots into bug
  reports.

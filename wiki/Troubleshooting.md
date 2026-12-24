# Troubleshooting

## The application does not start

Extract the complete package again and keep its runtime files beside the application. On macOS, preview builds are not notarized and may be blocked by system security settings.

## A file does not open

Check that the file is a supported local format and that its codec is available. Open **View → File details** to inspect its streams. Some damaged files do not contain enough information for the reader to identify their tracks.

## There is no sound

Open **Audio → Output device and sync** and choose the system default or an available device. If a device was disconnected, Kadrio reconnects when it returns. Use **Play without audio** when no usable output is available.

## Pro export does not start

Choose a supported source track and an unused destination with the extension required by the selected profile. Reinstall the complete Pro package if its bundled encoder is missing.

## Export fails while saving

The destination folder must be writable and the output name must be unused. If publishing fails after verification, use **Save as** to choose a new destination on the same filesystem.

For more help, open an issue in the [Kadrio repository](https://github.com/azenkwed/kadrio/issues).

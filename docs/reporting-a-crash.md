# Reporting a Crash

If PicoTorrent crashes, [open an issue](https://github.com/icmx/picotorrent/issues/new) with:

- What you did before the crash
- The log of that run. Each file in the `logs` folder is named by the time PicoTorrent was started
- The crash record. In Event Viewer, open *Windows Logs* > *Application*, find the error with the source *Application Error* and `PicoTorrent.exe` in the text, and copy the text

If installed, the `logs` folder is in `%LOCALAPPDATA%\PicoTorrent`. If not, it is next to `PicoTorrent.exe`.

> [!WARNING]
> The log and the crash record may contain info hashes, magnet links and file paths. Remove what you do not want to share.

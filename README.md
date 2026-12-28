<p align="center">
  <img src="data/darkmusic.svg" alt="" width="96">
</p>

<h1 align="center">DarkMusic</h1>

<p align="center">A YouTube Music client for Linux and Android, built with Qt 6, KDE Frameworks and Kirigami.</p>

---

DarkMusic plays music from YouTube Music without an account. Your library
(favorites, playlists and history) stays on your device.

## Features

- **Search** songs, albums, artists and playlists, and browse album and artist pages.
- **Your library**: favorites, listening history, most played, and playlists.
  - Reorder playlist tracks by dragging, or sort them by title, duration or
    date added.
  - Save YouTube Music playlists to your library.
- **Offline playlists**: keep a playlist's audio on the device. Tracks added to
  it later are downloaded too.
- **Synced lyrics**: tap the cover on the now-playing page. The current line
  follows the song, and tapping a line seeks to it.
- **Go to the album or artist** of any song from its menu, or by tapping the
  artist's name on the now-playing page.
- **Recently played tracks are cached**, so playing them again uses no data.
- **On Android**: playback in the background, a media notification, and the
  system's Material You colors.
- **On Linux**: follows the desktop's color scheme.

## Installing

Download DarkMusic from the [releases page](https://github.com/arthurcelestinoe/DarkMusic/releases):

| System | Package |
|---|---|
| Android 9 or later (arm64) | `DarkMusic-<version>-arm64.apk` |
| Any Linux distribution (x86_64) | `DarkMusic-<version>-x86_64.AppImage` |
| Ubuntu 26.04 and derivatives | `darkmusic_<version>-1~ubuntu26.04_amd64.deb` |
| Debian testing | `darkmusic_<version>-1~debianforky_amd64.deb` |
| Fedora 43, 44 | `darkmusic-<version>-1.fc43.x86_64.rpm`, `….fc44.x86_64.rpm` |
| openSUSE Leap 16.0, Tumbleweed | `darkmusic-<version>-1.leap16.0.x86_64.rpm`, `….tumbleweed.x86_64.rpm` |
| Arch Linux and derivatives | `PKGBUILD` (build it with `makepkg -si`) |

DarkMusic needs Qt 6.9 or later. Debian 13 ships an older Qt: use the AppImage
there.

## Privacy

DarkMusic has no account and no telemetry. It connects to:

- **YouTube Music**, through the InnerTube API that YouTube's own clients use,
  for search, catalog pages and audio streams.
- **[LRCLIB](https://lrclib.net)**, for synced lyrics. It receives the title,
  artist and length of a song only when you open its lyrics.

On Android, nothing of DarkMusic goes into the system's backup or its transfer
to a new device.

## Building

All building happens in containers (Podman), so nothing is installed on the
host. You need `podman` and a Linux machine.

```sh
./dev.sh image          # build the development container (Arch Linux, Qt 6, KF6)
./dev.sh build          # configure and build into build/
./dev.sh test           # run the tests
./dev.sh run build/bin/darkmusic
```

### Android

```sh
./dev.sh android-setup  # once: KDE Craft and the dependencies, into a volume
./dev.sh apk            # build-android/darkmusic-arm64-debug.apk
```

The APK is debug-signed. Install it with `adb install`.

### Command-line tool

`darkmusic-cli` exercises the backend without the UI:

```sh
build/bin/darkmusic-cli search "daft punk"
build/bin/darkmusic-cli lyrics "one more time daft punk"
build/bin/darkmusic-cli resolve <videoId>
```

## Contributing

[AGENTS.md](AGENTS.md) describes the architecture, the code conventions and the
known pitfalls. It is written for both people and AI coding agents.

Development happens on the `dev` branch: open pull requests against it.
Fixes for the latest release go to the `patch` branch, where they are tested
before they reach `master`, which holds the latest release.

## Credits

The [NPP-exe fork of Harmony Music](https://github.com/NPP-exe/Harmony-Music)
is DarkMusic's functional reference.

## License

DarkMusic is free software, released under the
[GNU General Public License v3.0 or later](LICENSES/GPL-3.0-or-later.txt).
The app's store metadata is under [CC0-1.0](LICENSES/CC0-1.0.txt).

Each file states its license with an [SPDX](https://spdx.dev) header, or in
[REUSE.toml](REUSE.toml) when it cannot have one. The project follows the
[REUSE](https://reuse.software) specification. Check it with `reuse lint`.

DarkMusic is not affiliated with, endorsed by or sponsored by YouTube or Google.

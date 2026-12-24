# AGENTS.md

Guidance for AI coding agents (and humans) working on DarkMusic.

DarkMusic is a YouTube Music client built with Qt 6, KDE Frameworks and
Kirigami, for Linux and Android. The functional reference is the
[NPP-exe fork of Harmony Music](https://github.com/NPP-exe/Harmony-Music), not the
abandoned original by anandnet.

## Working rules

- **Research before trial and error.** When a problem survives a first fix,
  or the cause is not clear from our own code, search the web, read upstream
  source or docs, and check bug trackers. Do this *before* trying more
  variations. Qt, KDE, Craft, Android and YouTube's InnerTube API all have
  version-specific behaviour that guessing will not find. Reading the actual
  source has paid off repeatedly here: Qt Multimedia's Android backend,
  `KColorSchemeManager`, the Kirigami Breeze theme plugin and Craft's options.
  Mention what you found and where.
- **Verify, don't assume.** A change is done when it has been built, tested
  and, for UI or playback, seen working. Use a screenshot on the desktop, or the
  phone over adb (see below). Report what was verified and what was not.
- **Add logging to find the cause, then remove it.** When behaviour is
  unclear, log the actual sequence of events (states, signals, requests)
  instead of reasoning about what it should be. Drop the temporary logging
  before finishing.
- **Never install anything on the host.** All building and running happens
  in containers through `./dev.sh`. If a tool is missing, add it to
  `container/Containerfile`.
- **Do not commit.** The maintainer commits. Suggest a commit message when
  asked.
- **The app id is `io.github.arthurcelestinoe.DarkMusic`.** This is not a KDE
  project: never use `org.kde.*` for our own ids.

## Building and running

| Command | What it does |
|---|---|
| `./dev.sh image` | Builds the dev container (Arch Linux, Qt 6, KF6). |
| `./dev.sh build` | Configures and builds into `build/` (Debug, Ninja). |
| `./dev.sh test` | Runs ctest. |
| `./dev.sh run <cmd>` | Runs a command in the container with display, audio and the host's Qt theme, e.g. `./dev.sh run build/bin/darkmusic`. |
| `./dev.sh android-setup` | Bootstraps KDE Craft and our dependencies into the `darkmusic-craft` volume. |
| `./dev.sh apk` | Builds the arm64 APK, debug-signed: `build-android/darkmusic-arm64-debug.apk`. |
| `./dev.sh android-shell` | A shell inside the Craft environment. |

- **Headless screenshot:**
  `./dev.sh run bash -c 'QT_QPA_PLATFORM=offscreen DARKMUSIC_SCREENSHOT=build/shots/x.png build/bin/darkmusic'`
  saves the window after 3 s and quits.
- **CLI:** `build/bin/darkmusic-cli search <query>` and
  `build/bin/darkmusic-cli resolve <videoId> [-v] [--db file]` exercise the
  backend without UI.
- **Dependencies on Android** come from the Craft blueprint at
  `packaging/craft/darkmusic/darkmusic.py`. A new KF6 or Qt module must be
  added there, then `./dev.sh android-setup` run again.
- **Icons on Android:** an icon used from QML must also be listed in
  `kirigami_package_breeze_icons(...)` in `src/app/CMakeLists.txt`. Otherwise
  it is blank on Android but fine on the desktop.

- **App icon:** `data/darkmusic.svg` on Linux; on Android the adaptive icon in
  `android/res/` (`ic_launcher*`). Change both together, and the store images in
  `fastlane/metadata/android/en-US/images/`, which F-Droid reads from the
  repository.

### Testing on the phone

The KDE Android CI image has adb. With the phone on USB:

```sh
podman run --rm --userns=keep-id --security-opt label=disable --device /dev/bus/usb \
  -v "$PWD:$PWD" -w "$PWD" invent-registry.kde.org/sysadmin/ci-images/android-qt611:latest \
  bash -c 'adb install -r build-android/darkmusic-arm64-debug.apk'
```

- Launch with
  `adb shell am start -n io.github.arthurcelestinoe.DarkMusic/org.qtproject.qt.android.bindings.QtActivity`.
- Drive it with `adb shell input tap/text/keyevent`, and look with
  `adb exec-out screencap -p > shot.png` and `adb logcat`.
- The first `input tap` after adb reconnects (every new container) tends to
  get lost. Send a harmless one first.
- Leave the device as you found it, e.g. restore `cmd uimode night` and stop
  playback.

## Architecture

The layers depend inward only. `core` knows nothing about YouTube, SQL, QML or
platforms.

```
src/core/        Domain types (Track, Playlist, StreamManifest), interfaces
                 (MusicProvider, StreamResolver, Library, KeyValueStore,
                 StreamCacheStore) and pure logic (PlayQueue,
                 CachingStreamResolver). Qt Core only.
src/providers/innertube/
                 YouTube backend: InnerTube /player (client fallback chain
                 from clients.json), YT Music search, visitorData.
src/storage/     SQLite implementations of the core storage interfaces.
src/audiocache/  Audio of the last played tracks, as files. AudioProxy serves a
                 track to the player over http://127.0.0.1 while downloading it,
                 so playing and saving share one download.
src/playback/    Player: resolves a stream and plays it with QMediaPlayer.
                 No queue; whoever owns the queue listens to finished(),
                 and to nearEnd() to preload() the next track into a second
                 QMediaPlayer.
src/platform/    OS integration: system colors (qt6ct/portal on Linux,
                 Material You on Android), and AndroidMediaControls: the media
                 notification and what keeps playback alive in the background
                 (android/src/.../PlaybackService.java).
src/app/         Composition root (main.cpp), QML models, AppContext (the
                 `App` QML singleton), QML pages.
src/cli/         Command-line tool for the backend.
```

- `main.cpp` builds every service and hands them to `AppContext`. QML never
  constructs services.
- New backend behaviour belongs behind a core interface, so it can be tested
  with fakes (see `tests/storage_test.cpp`).

## Ideas for later

Researched but not started, in `docs/ideas/`. Read the document before working on
one of them, and do not start one unasked.

- [Sync between devices](docs/ideas/device-sync.md)
- [User settings](docs/ideas/user-settings.md): choices made with a fixed
  default, to expose once there is a settings page.

## Code conventions

- **C++23**, built with KDE compiler settings: `-fno-exceptions`,
  `QT_NO_CAST_FROM_ASCII` and friends, `QT_NO_KEYWORDS`. Use `u"..."_s`,
  `Q_SIGNALS`, `Q_SLOTS` and `Q_EMIT`.
- **Errors** are values: `Result<T>` (`std::expected<T, Error>`) and
  `fail(kind, message)`. No exceptions.
- **Async** uses `QFuture` with `.then(context, ...)`. A continuation on an
  already-finished future can run before control returns to you. Do not
  infer "nothing happened yet" from state; compare request counters instead
  (see `Player`).
- **Comments** explain *why*, not *what*. Code and comments are in English.
  User-visible strings go through `i18n()`.
- **QML:** Kirigami components, `required property` in delegates, and logic
  in C++ (`AppContext`, models).

## Storage

- **Schema:** SQLite through QtSql. The schema lives in the `Migrations` list
  in `src/storage/Database.cpp`. **Never edit a released migration; append a
  new one** and bump the expected version in `storage_test.cpp`. Add a test
  that upgrades a database from the previous version.
- **Null text:** Qt binds a null `QString` as SQL `NULL`, which `NOT NULL`
  text columns reject. Pass text through `text()` in `SqliteLibrary.cpp`.
- **Upserts:** use `INSERT ... ON CONFLICT DO UPDATE`, never
  `INSERT OR REPLACE`. Replace deletes the row, and with it what references
  it.
- **Transactions:** wrap multi-statement changes in `Transaction` (RAII,
  rolls back unless committed).
- **Pragmas:** a statement that returns rows (e.g. `PRAGMA journal_mode`) must
  be `finish()`ed, or later `COMMIT`s fail.

## Known pitfalls

- **Stale Craft builds:** Craft calls an installed package "up to date" and
  skips compile and install. `build-apk.sh` passes `-i` for that reason.
- **Kirigami colors:** Kirigami reads colors through `KColorScheme`, not
  `QPalette`, and `KColorSchemeManager` resets the scheme on color-scheme
  changes. `SystemTheme` re-applies its own scheme queued after it.
- **Pages deleted by PageRow:** Kirigami deletes a page without a visual parent
  once it leaves the stack, even if a property still refers to it. Declare
  long-lived pages inside `pageStore` in `Main.qml`.
- **Ids shadowed inside `Menu`:** a delegate with `id: delegate` is not
  reachable from a `Menu` in it, because `Menu.delegate` wins and everything
  reads as `undefined`, without a warning.
- **Qt Multimedia end of track:** the Android backend reports the end of a
  track as `StoppedState` *before* `EndOfMedia`. `Player` defers its Idle
  decision accordingly.
- **`QMediaPlayer::setSource()` ignores a URL it already has**, even after an
  error. Clear the source first to load it again.
- **Edge-to-edge on Android 15+:** keep content clear of the system bars with
  `SafeArea.margins` (see `Main.qml`).
- **InnerTube:** without `visitorData`, the player endpoint answers with a
  bot check. IOS client URLs fail past ~512 KiB without a PO token. The
  resolver probes the last bytes of the stream to catch that.
- **Background on Android:** Qt stops its event loop when the app is hidden,
  unless the manifest sets `android.app.background_running`. The foreground
  service is needed as well, or Android freezes the process. From Java, post to
  a `Handler` of our own: `QtNative.runAction()` and
  `runOnAndroidMainThread()` wait until the app is visible again.
- **Plain HTTP on Android** is blocked, except to 127.0.0.1 for `AudioProxy`
  (`android/res/xml/network_security_config.xml`).
- **Throttled streams:** YouTube serves a request without a range at about
  30 KB/s. Android's MediaPlayer sends no `Range` header from position 0, so
  `PlayerResponse.cpp` puts `range=0-` in the URL. Test speed without a `Range`
  header (`curl` with one is always fast).
- **Seeking in WebM on Android** reads the file up to the target:
  `MatroskaExtractor` only uses the index of files with video. It is quick
  only as long as the download is.

# User settings

There is no settings page yet. These choices were made with a fixed default
and should become settings when one is added. Values can already be stored in
the `kv` table through `KeyValueStore` (see `audioCache.tracks` in `main.cpp`).

## Offline downloads only on Wi-Fi

Offline playlists (`OfflineAudio`) download over any network, mobile data
included. A setting should let the user restrict downloads to unmetered networks.

- `Platform::NetworkMonitor` only reports that the network *changed*. It would
  need to tell whether the current network is metered: `QNetworkInformation::isMetered()`
  (Qt 6.3+), or `ConnectivityManager.isActiveNetworkMetered()` on Android.
- `OfflineAudio` would then pause its queue while the network is metered, and
  resume it on `changed()`. Its `resetNetwork()` is already called on every change.
- The default is open to choice: downloading on mobile data surprises some users,
  and not downloading surprises others.

## Audio cache size

`AudioCache` keeps the last 20 played tracks. The `audioCache.tracks` key is
already read at startup, but nothing in the UI sets it. 0 turns the cache off.

## Backup of the library on Android

Nothing of the app goes into Android's backup or device transfer
(`android/res/xml/data_extraction_rules.xml`): the README promises the library
stays on the device. The user should be able to choose to back up the library,
and only the library: never the offline audio, which would also exceed the
25 MB that Auto Backup allows and stop the rest from being backed up.

- The rules are fixed in the APK and cannot change at run time. The way to make
  it a choice: include one file only, say `files/backup/library.json`, which the
  app writes (an export of playlists and favorites) while the setting is on,
  and deletes when it is turned off. Restoring imports it on first start.
- Backups to Google Drive are end-to-end encrypted only when the device has a
  screen lock: say so next to the setting.
- Keep excluding everything else, in both `<cloud-backup>` and
  `<device-transfer>`, and the history unless the user asks for it too.

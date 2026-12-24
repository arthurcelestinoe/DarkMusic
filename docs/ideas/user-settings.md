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

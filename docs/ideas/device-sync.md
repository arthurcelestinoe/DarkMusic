# Idea: sync favorites and playlists between devices

Status: **idea, not started.** Researched in December 2026.

Goal: link DarkMusic on the PC and on the phone, so that both have the same
favorites and playlists, without an account or a server.

Not in the first version: listening history (easy to add on the same base),
remote control, and "continue on the other device".

## Why not through KDE Connect

The first thought was to let KDE Connect carry the data. Its source
(desktop 26.08 and Android, December 2026) says otherwise:

- **Android:** plugins are compiled into the app. We found no way for another app
  to send data through it, other than the share menu, where the user picks the
  device every time.
- **Desktop:** it loads plugins from a directory, and D-Bus can share URLs, text
  and files, but not send packets of our own (`Device::sendPacket` is not on
  D-Bus). Without the Android side that is not enough.

| Option | Verdict |
|---|---|
| A plugin in KDE Connect itself | KDE would have to accept a plugin for one app |
| DarkMusic speaks the KDE Connect protocol | It would show up as one more device there, for little gain |
| **A link of our own, on the same model** | **Preferred.** Works without KDE Connect installed |

KDE Connect is still useful for remote control: with MPRIS on Linux (an
implementation of `core/MediaControls.h`), it should control the PC from the
phone with no further code. The other way round may already work through the
Android media session. Neither has been tested.

## How the data would merge

- **Favorites:** per track, the latest action wins, removing included.
- **Tracks in a playlist:** additions from both sides are kept, and removals
  apply to both. If both changed the order, the latest order wins.
- **Playlist name and description:** the latest change wins.
- **Deleted on one side, edited on the other:** kept if the edit came later. When
  in doubt, keep.
- **First sync:** the union of both sides. Nothing is deleted. Playlists with the
  same name stay separate, as they may be different.

"Latest" depends on the clocks, so compare them when connecting and warn if they
are far apart.

## What the database lacks

- Playlists and their entries have local integer ids. They need ids that are
  unique across devices.
- Removals leave no trace, so a removed item would come back from the other
  device. They need a record of what was removed, and when.
- The time of the last change, per favorite, playlist name and order.

This takes a new migration that keeps the existing data.

## How it would connect

- Both devices find each other on the local network. The user compares a code on
  the two screens and confirms, once. From then on each only accepts the other's
  key, over an encrypted connection.
- They sync when both are running on the same network. Changes made elsewhere
  wait for the next time.

## Steps

1. Database: the migration above.
2. Merging: the rules as plain logic in `core`, tested with two in-memory
   databases and no network. Steps 1 and 2 do not depend on the transport.
3. Connection: discovery, pairing, encryption.
4. UI: link a device, see the sync status, unlink.

## Risks and open questions

- **Device certificates (the largest risk):** Qt does TLS, but has no API to
  create a certificate. Either use OpenSSL directly or a pre-shared key agreed
  on while pairing. Prototype this on the phone before the rest of step 3.
- **Android local network access** is being restricted and may need a permission.
  Check the current rules when starting.
- **Networks that isolate devices** (guest and public Wi-Fi) will not work.
- **Background on Android:** the app only keeps running while it plays, so syncing
  happens with it open or playing.

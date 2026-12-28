# User settings

Choices made with a fixed default, to become settings. The settings page
(`SettingsPage.qml`) shows what `Settings` (`src/app/Settings.h`) keeps in the
`kv` table; main.cpp hands each value to the service it concerns.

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

# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Sourced by the Craft build scripts. invent.kde.org answers 403 to GitHub's
# runners, so with DARKMUSIC_KDE_MIRRORS=1 (set by CI) git fetches KDE's
# repositories from their official mirrors on GitHub instead. The mirrors are
# flat: invent.kde.org/<group>/<name> is github.com/KDE/<name>. Craft fetches
# its own code and blueprints with git, so this covers it too.
if [[ "${DARKMUSIC_KDE_MIRRORS:-}" == 1 ]]; then
    git config --global --unset-all url.https://github.com/KDE/.insteadOf || true
    for group in packaging sdk kde frameworks plasma libraries; do
        git config --global --add url.https://github.com/KDE/.insteadOf "https://invent.kde.org/$group/"
    done
fi

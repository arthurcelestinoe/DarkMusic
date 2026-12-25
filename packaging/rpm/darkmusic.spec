# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# One spec for Fedora and openSUSE. Build requirements are named by what they
# provide, which both understand; run-time ones differ, see below.

# openSUSE's cmake macros build with make unless told otherwise; Fedora's
# ignore this.
%global __builder ninja

Name:           darkmusic
Version:        @VERSION@
Release:        1%{?dist}
Summary:        YouTube Music client
License:        GPL-3.0-or-later
URL:            https://github.com/arthurcelestinoe/DarkMusic
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  cmake(Qt6Core) >= 6.9
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Multimedia)
BuildRequires:  cmake(Qt6Network)
BuildRequires:  cmake(Qt6Qml)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  cmake(Qt6QuickControls2)
BuildRequires:  cmake(Qt6Sql)
BuildRequires:  cmake(Qt6Svg)
BuildRequires:  cmake(Qt6Test)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(KF6ColorScheme)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6Kirigami)
BuildRequires:  desktop-file-utils

# QML modules and plugins are loaded at run time: rpm cannot find them.
%if 0%{?suse_version}
BuildRequires:  kf6-extra-cmake-modules
BuildRequires:  ninja
BuildRequires:  qt6-sql-sqlite
BuildRequires:  appstream-glib
Requires:       kf6-breeze-icons
Requires:       kf6-kirigami-imports
Requires:       kf6-qqc2-desktop-style
Requires:       libQt6Svg6
Requires:       qt6-declarative-imports
Requires:       qt6-multimedia
Requires:       qt6-network-tls
Requires:       qt6-sql-sqlite
%else
BuildRequires:  extra-cmake-modules
BuildRequires:  ninja-build
BuildRequires:  libappstream-glib
Requires:       breeze-icon-theme
Requires:       kf6-kirigami
Requires:       kf6-qqc2-desktop-style
Requires:       qt6-qtdeclarative
Requires:       qt6-qtmultimedia
Requires:       qt6-qtsvg
%endif

%description
DarkMusic plays music from YouTube Music without an account. Favorites,
playlists and history stay on the device.

It searches songs, albums, artists and playlists, keeps playlists offline,
and shows synced lyrics.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake %{!?suse_version:-G Ninja} -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDARKMUSIC_BUILD_CLI=OFF
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.arthurcelestinoe.DarkMusic.desktop
appstream-util validate-relax --nonet %{buildroot}%{_datadir}/metainfo/io.github.arthurcelestinoe.DarkMusic.metainfo.xml
export QT_QPA_PLATFORM=offscreen
%ctest

%files
%license LICENSES/GPL-3.0-or-later.txt
%doc README.md
%{_bindir}/darkmusic
%{_datadir}/applications/io.github.arthurcelestinoe.DarkMusic.desktop
%{_datadir}/icons/hicolor/scalable/apps/io.github.arthurcelestinoe.DarkMusic.svg
%{_datadir}/metainfo/io.github.arthurcelestinoe.DarkMusic.metainfo.xml

%changelog
* @DATE@ Arthur Celestino <arthurcelestinoe@users.noreply.github.com> - @VERSION@-1
- Release @VERSION@.

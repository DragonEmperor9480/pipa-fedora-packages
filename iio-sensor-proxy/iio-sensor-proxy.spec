# Based on the pocketblue/packages iio-sensor-proxy spec.
# Patch0002 is the pipa SSC claim-race fix by Hemanth Nandipati (maakiopus),
# from https://github.com/maakiopus/PKGBUILDs-pipa (commits 92ac0fe, e0279c5, 2f0e2f1):
# without it the accelerometer stays at orientation 'undefined' and auto-rotate is dead.
# Patch0003 broadcasts changes of the Has* properties, so KWin notices the
# accelerometer that appears late at boot even when auto-rotation is set to manual.

%global commit 0085ddf8ecb173a1c5fcf2344aa40e561125354f

Name:           iio-sensor-proxy
Version:        3.9
Release:        1.pipa2
Summary:        IIO accelerometer sensor to input device proxy

# tests/unittest_inspector.py is LGPL-2.1-or-later but it is not packaged
License:        GPL-3.0-or-later
URL:            https://gitlab.freedesktop.org/hadess/iio-sensor-proxy
Source0:        %{url}/-/archive/%{commit}/%{name}-%{commit}.tar.gz

Patch0001:      0001-WIP-iio-sensor-proxy.c-Do-not-exit-based-on-sensor-e.patch
Patch0002:      0002-enable-claimed-sensors-on-open.patch
Patch0003:      0003-broadcast-changes-of-the-Has-properties.patch

BuildRequires:  meson
BuildRequires:  gcc
BuildRequires:  git-core
BuildRequires:  gtk-doc
BuildRequires:  pkgconfig(udev)
BuildRequires:  pkgconfig(systemd)
BuildRequires:  pkgconfig(libssc)
BuildRequires:  pkgconfig(gio-2.0)
BuildRequires:  pkgconfig(gudev-1.0)
BuildRequires:  pkgconfig(polkit-gobject-1)
BuildRequires:  systemd
BuildRequires:  umockdev
BuildRequires:  python3-dbusmock
%{?systemd_requires}

Requires:       libssc
Requires:       dbus

%description
%{summary}.

%package docs
Summary:        Documentation for %{name}
License:        GFDL-1.1-or-later
BuildArch:      noarch

%description docs
This package contains the documentation for %{name}.

%prep
%autosetup -S git_am -n %{name}-%{commit}

%build
%meson -Dgtk_doc=true -Dgtk-tests=false -Dssc-support=enabled
%meson_build

%install
%meson_install

%post
%systemd_post %{name}.service

%preun
%systemd_preun %{name}.service

%postun
%systemd_postun_with_restart %{name}.service

%files
%license COPYING
%doc README.md
%{_bindir}/monitor-sensor
%{_libexecdir}/%{name}
%{_unitdir}/%{name}.service
%{_udevrulesdir}/*-%{name}.rules
%{_datadir}/dbus-1/system.d/net.hadess.SensorProxy.conf
%{_datadir}/polkit-1/actions/net.hadess.SensorProxy.policy

%files docs
%dir %{_datadir}/gtk-doc/
%dir %{_datadir}/gtk-doc/html/
%{_datadir}/gtk-doc/html/%{name}/

%changelog
%autochangelog

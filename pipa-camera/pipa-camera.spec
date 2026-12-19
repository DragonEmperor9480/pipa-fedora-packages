Name:           pipa-camera
Version:        1.0
Release:        1%{?dist}
Summary:        Xiaomi Pad 6 camera app and PipeWire video sources
License:        GPL-2.0-only AND LGPL-2.1-or-later
ExclusiveArch:  aarch64
BuildRequires:  gcc
BuildRequires:  pkgconfig(gtk+-3.0)
BuildRequires:  pkgconfig(wayland-client)
BuildRequires:  pkgconfig(epoxy)
BuildRequires:  pkgconfig(libpipewire-0.3)
BuildRequires:  pkgconfig(gstreamer-1.0)
BuildRequires:  desktop-file-utils
BuildRequires:  systemd-rpm-macros
Requires:       v4l-utils
Requires:       util-linux-core
Requires:       libnotify
Requires:       pipewire
Requires:       wireplumber
Suggests:       snapshot

%sourcelist
91-pipa-camera.conf
calibrate-front
camera.c
capture.inc
check
color.inc
dark-map.c
display.inc
engine.inc
focus.inc
front.inc
motion.inc
orientation.inc
photo.inc
pipa-camera.desktop
pipa-source@.service
route
snapshot-preview
snapshot-preview.c
source.c
start
test-focus.c
test-front.c
test-motion.c
test-quality.c
test-rotation.c

%description
Direct CAMSS capture and software processing for the HI846 and OV13B10.
Includes a full-resolution camera app and two on-demand PipeWire sources.

%prep
%setup -q -T -c
cp %{_sourcedir}/*.inc %{_sourcedir}/*.c %{_sourcedir}/check .

%build
%set_build_flags
app="gtk+-3.0 epoxy wayland-client"
%{__cc} $CFLAGS -O3 camera.c -o pipa $LDFLAGS $(pkg-config --cflags --libs $app) -lm
%{__cc} $CFLAGS -O3 -Wno-unused-function source.c -o pipa-source $LDFLAGS $(pkg-config --cflags --libs $app libpipewire-0.3) -lm
%{__cc} $CFLAGS dark-map.c -o dark-map $LDFLAGS
%{__cc} $CFLAGS -fPIC -shared snapshot-preview.c -o libgstpipapreview.so $LDFLAGS $(pkg-config --cflags --libs gstreamer-1.0)

%install
app=%{buildroot}%{_libexecdir}/%{name}
install -d "$app/gst-preview"
install -m755 pipa pipa-source dark-map "$app/"
for script in start route calibrate-front; do
    install -m755 %{_sourcedir}/$script "$app/"
done
install -m755 libgstpipapreview.so "$app/gst-preview/"
install -Dm755 %{_sourcedir}/snapshot-preview %{buildroot}%{_bindir}/pipa-snapshot
install -Dm644 %{_sourcedir}/pipa-camera.desktop %{buildroot}%{_datadir}/applications/pipa-camera.desktop
install -Dm644 %{_sourcedir}/91-pipa-camera.conf %{buildroot}%{_datadir}/wireplumber/wireplumber.conf.d/91-pipa-camera.conf
units=%{buildroot}%{_userunitdir}
install -Dm644 %{_sourcedir}/pipa-source@.service "$units/pipa-source@.service"
mkdir -p "$units/graphical-session.target.wants"
for side in front rear; do
    ln -s ../pipa-source@.service "$units/graphical-session.target.wants/pipa-source@$side.service"
done

%check
bash check
desktop-file-validate %{buildroot}%{_datadir}/applications/pipa-camera.desktop

%files
%{_libexecdir}/%{name}
%{_bindir}/pipa-snapshot
%{_datadir}/applications/pipa-camera.desktop
%{_datadir}/wireplumber/wireplumber.conf.d/91-pipa-camera.conf
%{_userunitdir}/pipa-source@.service
%{_userunitdir}/graphical-session.target.wants/pipa-source@*.service

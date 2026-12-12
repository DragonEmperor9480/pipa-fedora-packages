Name: pipa-sensor-restart
Version: 0.2
Release: 1
Summary: Sensor (auto-rotate) setup and suspend/resume handling for Xiaomi Pad 6 (pipa)
License: Unknown
BuildArch: noarch

# The suspend/resume units, bridge script, sleep hook and udev/systemd snippets
# are adapted from https://github.com/maakiopus/PKGBUILDs-pipa (device-xiaomi-pipa)
# by Hemanth Nandipati (maakiopus).
Source1: 82-pipa-sensors-accel.rules
Source2: pipa-sensor-bridge
Source3: pipa-sensors-suspend.service
Source4: pipa-sensors-resume.service
Source5: pipa-sensor-stop
Source6: iio-sensor-proxy-hexagonrpcd.conf
Source7: hexagonrpcd-sdsp-pipa.conf
Source8: 90-pipa-sensors.preset

BuildRequires: systemd-rpm-macros

Requires: pipa-sensors
Requires: hexagonrpc
# patched build with the SSC claim-race fix (see the iio-sensor-proxy package)
Requires: iio-sensor-proxy >= 3.9-1.pipa1

%description
Makes the Xiaomi Pad 6 accelerometer (auto-rotate) work and keeps it working
across suspend:
- marks the SDSP fastrpc node as an SSC accelerometer for iio-sensor-proxy
- starts iio-sensor-proxy after hexagonrpcd-sdsp
- stops the sensor bridge and iio-sensor-proxy before suspend and starts them
  again after resume, so the SLPI sensor DSP does not crash and the proxy does
  not hang on wakeup

%install
install -Dm0644 %{SOURCE1} %{buildroot}%{_udevrulesdir}/82-pipa-sensors-accel.rules
install -Dm0755 %{SOURCE2} %{buildroot}%{_libexecdir}/pipa-sensor-bridge
install -Dm0644 %{SOURCE3} %{buildroot}%{_unitdir}/pipa-sensors-suspend.service
install -Dm0644 %{SOURCE4} %{buildroot}%{_unitdir}/pipa-sensors-resume.service
install -Dm0755 %{SOURCE5} %{buildroot}%{_prefix}/lib/systemd/system-sleep/pipa-sensor-stop
install -Dm0644 %{SOURCE6} %{buildroot}%{_unitdir}/iio-sensor-proxy.service.d/hexagonrpcd.conf
install -Dm0644 %{SOURCE7} %{buildroot}%{_unitdir}/hexagonrpcd-sdsp.service.d/pipa.conf
install -Dm0644 %{SOURCE8} %{buildroot}%{_presetdir}/90-pipa-sensors.preset

%post
%systemd_post hexagonrpcd-sdsp.service pipa-sensors-suspend.service pipa-sensors-resume.service

%preun
%systemd_preun pipa-sensors-suspend.service pipa-sensors-resume.service

%postun
%systemd_postun pipa-sensors-suspend.service pipa-sensors-resume.service

%files
%{_udevrulesdir}/82-pipa-sensors-accel.rules
%{_libexecdir}/pipa-sensor-bridge
%{_unitdir}/pipa-sensors-suspend.service
%{_unitdir}/pipa-sensors-resume.service
%{_prefix}/lib/systemd/system-sleep/pipa-sensor-stop
%dir %{_unitdir}/iio-sensor-proxy.service.d
%{_unitdir}/iio-sensor-proxy.service.d/hexagonrpcd.conf
%dir %{_unitdir}/hexagonrpcd-sdsp.service.d
%{_unitdir}/hexagonrpcd-sdsp.service.d/pipa.conf
%{_presetdir}/90-pipa-sensors.preset

%changelog
* Sat Dec 12 2026 DragonEmperor9480 - 0.2-1
- Replace the post-resume restart hack with maakiopus' suspend/resume handling:
  stop hexagonrpcd-sdsp and iio-sensor-proxy before sleep, start them after
- Add the ssc-accel udev tag so iio-sensor-proxy finds the accelerometer
- Order iio-sensor-proxy after hexagonrpcd-sdsp; keep Restart=always for the bridge
- Enable hexagonrpcd-sdsp and the suspend/resume units via preset
- Require pipa-sensors, hexagonrpc and the patched iio-sensor-proxy
- Based on https://github.com/maakiopus/PKGBUILDs-pipa by Hemanth Nandipati

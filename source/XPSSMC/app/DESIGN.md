# XPSSMC monitor - forked from the Acer 5920G AspireSMC monitor (DESIGN notes below are the Acer ones)

## Intent
The owner wants fan control and sensor readouts always at hand on 10.6 / 10.7 (MacBookPro4,1 SMBIOS), plus "anything
else the laptop has that I don't normally get to see or change from Mac OS X", and one-click log collection.

## Goals
- Menu bar title: hottest CPU core temperature + fan RPM ("62° 2400rpm").
- Menu (approved sketch, 17:16):
  - CPU temp (core 0 / core 1), effective MHz, busy %; GPU temp + core/shader/memory MHz; chipset (MCH) and EC sensor
    temps; fan RPM + EC level.
  - Fan submenu: Automatic, or a minimum level 1-4 (labels show each level's RPM window). The EC firmware can always go
    higher; the menu only sets a floor.
  - Battery health % (MaxCapacity / DesignCapacity), cycle count, temperature, watts.
  - CPU turbo (IDA) seconds, throttle (TCC / PROCHOT) seconds, core voltage.
  - SSD link power state (SMC5920G `sata-boot`: "host LPM on/off").
  - Last wake result (SMC5920G `last-sleep`).
  - WiFi / Bluetooth: On / Off / Restart radio.
  - Collect boot logs... (Terminal, asks for the password), Collect performance report..., Open Acer 5920G
    Preferences..., Start at login, Quit.
- Refresh: every 2 s while the menu is open, every 5 s while closed.

## Non-goals / anti-goals
- No CPU throttle point or IDA switch (kext work; later).
- Must not cost noticeable CPU or memory, must not need Python, must not change anything except the fan floor, the
  radios and running the collectors.
- No Dock icon, no window.

## Constraints
- 10.6.0+ x86_64 (also runs on 10.7). Built on Linux without an Apple SDK, like Acer5920G.prefPane: plain C on the
  Objective-C runtime, hand-written .tbd stubs (libSystem, libobjc, CoreFoundation, IOKit, + AppKit, Foundation),
  ld64.lld `-platform_version macos 10.6.0`.
- Data only from the IORegistry (SMC5920G, AppleSmartBattery). Writing SMC keys through AppleSMC needs root on a
  real AppleSMC, so the fan floor goes through SMC5920G setProperties like the radios (kext 1.5.3).

## Approaches
1. Native C app (picked: owner handed over the how; zero runtime cost, same toolchain as the prefpane, no OS-version
   PyObjC differences).
2. Python + PyObjC (rejected: ~30-40 MB resident and a Python interpreter in the menu bar all day).

## Decided
- App: `Acer5920G Monitor.app` (CFBundleIdentifier org.acer5920g.monitor, LSUIElement 1, LSMinimumSystemVersion
  10.6.0), installed to /Applications by `install-acer5920g-monitor.command` (Extras), which also writes the LaunchAgent
  ~/Library/LaunchAgents/org.acer5920g.monitor.plist and starts it. "Start at login" adds / removes that plist.
- Collectors: copies of collect-boot-logs.command / collect-perf.command inside the app's Resources, opened in
  Terminal (NSWorkspace openFile:withApplication:"Terminal").
- Fan floor persisted with CFPreferences (org.acer5920g.monitor "FanFloorLevel") and re-applied at launch.
- SMC5920G 1.5.3: setProperties `fan-menu-level` (0 = automatic, 1-4); publishes `fan-level-rpm` (4 x {low, high}
  RPM of the current window table), `fan-menu-level`, and live `gpu-temp`, `ec-cpu-temp`, `ec-gpu-temp`, `mch-temp`
  every 2 s. Floor = max(SMC F0Mn/F0Tg floor, menu level), applied by the existing fanControl().
- Values missing from an older kext are shown as "-"; the fan submenu is disabled without `fan-level-rpm`.

## Left to the builder
- Exact menu wording / ordering within the approved sketch; number formatting.

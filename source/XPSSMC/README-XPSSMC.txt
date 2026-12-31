Technical notes for XPSSMC and its tools, newest changes first in each part. To install, read READ ME FIRST.txt or the
README on GitHub instead. A few notes name parts that this package doesn't have; the README lists those.

XPSSMC for the Dell XPS 15 9550 (macOS 15 Sequoia / 26 Tahoe), 20 Nov 2026
Forked from the Acer Aspire 5920G project's AspireSMC (menu bar app, preference pane, kext, EFI maker, log collector).

New defaults (defs1, 23 Dec 2026)
  Install XPS EFI now picks these by itself: Wi-Fi 6, the 20 MHz router fix, faster Wi-Fi after opening the lid, WPA3,
  the driver log, Bluetooth power saving, the Wi-Fi memory fix, the AirPods sound fix, the fuller speaker bass, the AirDrop
  driver (Intel AX cards) and Thunderbolt. A laptop that already has an EFI gets them once, with the first install from this version; what is switched off after
  that stays off (Advanced, and Extra Options beside Wi-Fi). The line "defaults 1223" in /Library/Application Support/XPSSMC/
  efi-options.txt marks that. Thunderbolt On is the old test stage 4; a rescue USB always has it off.

AirDrop Wi-Fi driver (airdrop3, 22 Dec 2026): the default on Intel AX cards (AX200, AX1650, AX210, AX1675)
  BEFORE YOU UPDATE macOS: pick the Standard Wi-Fi driver in Install XPS EFI, install and restart, then update. With the
  AirDrop driver on, the update can fail. Turn automatic macOS updates off while you use it. After the update, pick AirDrop
  again; on a macOS version the drivers don't know yet, AirDrop stays off and Wi-Fi works.
  BEFORE THE FIRST INSTALL with it: make a rescue USB (Make Rescue USB) and start from it once: at the Dell logo press F12 and
  pick the USB stick. If the laptop ever doesn't start: start from that stick, open Install XPS EFI and use Put Back, or
  pick the Standard driver and install. The stick never uses the AirDrop or Experimental driver; a Broadcom card keeps its
  own. Safe Mode does not help here.
  Switches (boot-args): -btleadvoff = the Bluetooth part off; -itlawdloff = AirDrop off, Wi-Fi stays.
  Other people nearby can see the laptop in AirDrop, as with any Mac: set AirDrop to Contacts Only or No One if you don't want that.
  Not tested yet: closing the lid on battery, a night asleep, Instant Hotspot on macOS 26.7.4 (25G429). If Wi-Fi or waking
  fails, go back to Standard.

Apple Music fix (music1, 23 Dec 2026, macOS 26 only, off by default)
  Apple Music plays without sound on this laptop because its Intel ME refuses the key exchange (OSStatus -15842). "Apple Music fix" in
  Install XPS EFI (or XPSSMC_MUSIC=on) loads XPSMusicFix.kext, which hides the video engine from the Music app only, so macOS uses its own
  software method. No other app changes. Off: untick it, or boot-arg -xmusicoff. Kernel log: xmusic. Works on the laptop (23 Dec 2026).
  Not covered: protected video in Safari and the TV app (Netflix, Disney+, Apple TV+). macOS 11 and later has no software method for
  it, so it needs the Intel ME or a supported AMD card. Use Chrome or Firefox, which bring their own. Spotify's app needs no fix.

Test add-ons by other authors (addons1, 30 Dec 2026)
  Install XPS EFI > Advanced > Test Add-ons… (beside Processor). Six extras, none
  tried on this laptop before it shipped. Switching one off brings back what it stood in for; a rescue USB never has them on.
  In Terminal: XPSSMC_EPP / XPSSMC_BTU / XPSSMC_IOHDA = on | off ./install-xps-efi.command, and the words cstate, cstate-off
  in XPSSMC_EXTRAS for install-xps-extras.command. Their files, licences and checksums are in
  thirdparty/addons (PINS.sha256; the build stops when one differs).
  - IntelSpeedShiftEPP 2.0.0 (xnpty; macOS 13+; not in this package: its repository has no licence): writes the processor's
    energy preference every 15 s by power source. Charger = the Processor choice (0, 128 or 192 through issepp_ac_p),
    battery 176, under 20 % 200; Battery Saver holds 192 on battery too. Not switched on beside CPUTune or HWPEnable.
    Off for one start: boot-arg -isseppoff.
  - IntelBTUnified 1.3.3 (laguillo, GPL-3.0; macOS 12+; Intel card with the Standard or AirDrop driver): one driver in place
    of IntelBluetoothFirmware, IntelBTPatcher and BlueToolFixup. Beside BTLEAdvFixup (AirDrop driver, macOS 15.2+) its own
    IntelBTPatcher part is off (-ibtupatchoff), because both would patch the same function. It reads -btlfxa2dpcheck, the
    AirPods sound fix, as BlueToolFixup does. Shut down fully once after installing. -ibtoff switches off its patches only, not its
    firmware loading.
  - IOAudioHDA "2.0.1 XPS 2" (chris1111's 2.0.1, GPL-3.0 + Apple's IOAudioFamily licence, changed by us: see the entry
    xps-1230i at the end; macOS 10.15+): another sound driver in place of AppleALC and SimpleHDA. The headset microphone,
    headset type and buttons work with it (helper 1.9), and fuller bass since xps-spkbass2 (at the end). Off for one
    start: -iahdaoff. Without its headset part for one start: -iahdanojack.
  - C-State Analyzer 0.8.1 build 94 (maddog860, MIT; macOS 13+): the program C-State Analyzer Viewer in Applications, nothing
    in the EFI. A copy this installer didn't put there is left alone.
  - IntelBTWakeFix 0.4.0 (brkbrlz16, MIT; macOS 26 only; Intel card with the Standard or AirDrop driver; added 30 Dec, btw1):
    after a wake bluetoothd waits until the card is back (5 s at most) and a bluetoothd that got stuck is ended once. Built
    by build-xps.command from thirdparty/addons-src (its author publishes no built file; a failed build only leaves it out).
    Always with -ibtnoreenum, so it never resets the card. Never with IntelBTUnified: switching that on switches this off.
    XPSSMC_BTW = on | off. Off for one start: -ibtwakeoff. Only worth having when Bluetooth needs 15 s or more after a wake.
  - Real battery percentage (ours, batpct1, 30 Dec; XPSSMC_BATPCT = on | off): the Processor profile with
    PublishBatteryFactors off (kexts/cpu/<profile>/Info-real.plist, made by tools/cpu-epp.py). macOS then shows the charge
    as it is instead of 20-95 % stretched to 20-100 %. The menu bar app, XPSSMC and hibernation's own test read the battery
    driver directly and never were stretched; pmset and macOS's 50 % hibernation step follow the shown number, so that
    step comes about 2 points of real charge earlier. Under 20 % nothing differs. A rescue USB is always made without it.
  Two of them come on by themselves (batdef1, eppdef1; 30 Dec, owner
  ):
  the first install on this laptop switches on the real battery percentage and IntelSpeedShiftEPP, once, and says so in its
  summary. The lines "bpdefault 1230" and "eppdefault 1230" in efi-options.txt record that; from then on the switches under
  Test Add-ons decide, and Off stays off. Never on a rescue USB. A package without one of them just leaves it out, and a
  later install tries again. If the laptop does not start with IntelSpeedShiftEPP: rescue USB, then switch it off there.
  The other four stay off until they are switched on.
  How a pushed-aside driver is marked: "(add-on <id> off)" or "(add-on <id> max=<old MaxKernel>)" in its Comment in
  config.plist; every install first undoes these marks, then sets them again for the add-ons that stay on. What is on:
  the lines "addon <id> on|off" in /Library/Application Support/XPSSMC/efi-options.txt.

Undervolt: processor voltage and power limits (uv1c, 30 Dec 2026)
  Install XPS EFI > Advanced > Power > Undervolt: Off, 50, 80 or 100 mV (recommended). 100 mV is on by default (80 mV
  until 31 Dec 2026), in the Basic view too, on a macOS where nothing was chosen yet; what is set stays, Off as well. In Terminal:
  XPSSMC_EXTRAS=uv-100 ./install-xps-extras.command (uv-1 to uv-125, uv-off). Not on a rescue USB.
  What VoltageShift does, built into XPSSMC 1.4.22 (kext/XPSSMC_uv.h, own code) with a small helper that then runs by itself:
  /Library/Application Support/XPSSMC/xps-undervolt, started by launchd.
  - Normally: that much less for the processor's cores and cache, Dell's own power limits (45 W, 56 W for short bursts).
  - Low Power Mode: the same, and 20 W / 25 W. Follows macOS's switch within a second or so (macOS 12 or later).
    It was 15 W until uv1d: on the laptop (31 Dec 2026) the processor then fell to 800 MHz while the graphics worked. An install
    moves the old pair 15 / 25 in undervolt.conf to 20 / 25 once; other values stay.
  - The voltage needs the BIOS setting "Overclocking lock" off. With the lock on only the power limits change; XPSSMC looks at
    the lock every time. Dell's BIOS 1.14.0 reads the setting early in a start and then switches it on again, at every start,
    so switching it off by hand (picker, Space, XPS BIOS, 2, Y, shut down) holds for one start only.
    Since uv2 (31 Dec 2026) XPSUnlock.efi (uefi/xpsunlock, an OpenCore driver) switches it off after that, at every start, so the
    next start is always open. The install adds it to UEFI > Drivers while the undervolt is on and takes it out with it; the
    first start after the install is still locked. It changes that one byte, only on an XPS 15 9550 with BIOS 1.14.0, and not
    with -xpssmc-nouv. EFI/OC/dumps/xpsunlock.txt has its last result, Setup-prelock-orig.bin there the setting as it was. A
    rescue USB has it switched off. After any start XPS BIOS and BIOS tools show what the NEXT start gets; the lock of this
    start is uv-lock in ioreg (0 open, 1 locked).
    The lock is Dell's fix for Plundervolt (DSA-2019-184): a program with administrator rights could disturb Intel SGX by lowering
    the voltage. SGX is off in this laptop's BIOS. the owner chose to switch the lock off (30 Dec 2026).
  - Dell's voltage and limits come back before every sleep, restart and shut down, and count for the first minute after a start.
  - If the laptop ends without that (a freeze, the power button), or the processor reports corrected cache errors, the next
    voltage is 20 mV nearer to Dell's, and off after the third time. Another value in the settings starts afresh.
  - Settings: undervolt.conf beside the helper (on, mv, lowmv, pl1, pl2, lowpl1, lowpl2). After an edit:
    notifyutil -p org.xpssmc.undervolt.conf. What is set now: undervolt.state there, or xps-undervolt --status.
  - Brake guard (XPSSMC 1.4.27, 31 Dec 2026): on battery something outside the processor pulls its emergency brake (PROCHOT) under
    load, at 57 C; most likely Dell's controller, for the battery's sake. The processor then falls to its slowest and climbs again,
    many times a minute. The brake stays; while it keeps coming, XPSSMC lowers the power limits (28 W, then 2 W at a time, 16 W at
    least) until it stops, and gives a watt back after each quiet minute. "cpu-limits" of XPSSMC in ioreg says what it does.
    Boot-arg -xpssmc-noguard: without it.
  - After a sleep (XPSSMC 1.4.28, 31 Dec 2026): Dell's firmware leaves its peak limit and its limit for the whole laptop off after a
    sleep. XPSSMC puts back the values that stood there before ("cpu-limits": "put back after a sleep"). It never writes others.
  - Boot-arg -xpssmc-nouv: XPSSMC leaves voltage and limits alone.
  - Speed Shift under load on battery (XPSSMC 1.4.29, 31 Dec 2026, in the place of IntelSpeedShiftEPP): after 10 s with 12 W or more
    in the processor XPSSMC sets macOS's own number behind machdep.xcpm.epp_override to 176, and back to 0 after 30 s below 8 W or
    with the charger. macOS then asks the processor for a steady 2.6 GHz instead of 128's 2.2 to 2.55 GHz with the brake, and
    keeps it (IntelSpeedShiftEPP's value was gone within seconds). Short bursts keep their full speed. Nothing in Low Power Mode.
    "cpu-speedshift" of XPSSMC in ioreg says what it does. Boot-arg xpssmc-epp=<1..255>: another value, xpssmc-epp=0: without it.

Small things of 30 Dec 2026 (log2, batline1, fan1)
  - log2: run from Install XPS EFI, install-xps-extras.command also adds its lines to /tmp/xpssmc-install.log (after a line
    "==== <date> extras: <what was picked>") and makes /Library/Logs/XPSSMC/xpssmc-install.log again, so Collect Logs'
    install-log.txt says what the menu bar app, pane, Spotlight and add-on steps did. Before, that log ended with the EFI
    step. Run from Terminal nothing changes. Install XPS EFI 2.9.7 leaves those lines out of what it shows from the log,
    because it shows them from its result file already.
  - batline1: the menu bar app's 10 minute battery line in wake.log (Troubleshooting installs only) also says the
    backlight in percent, whether the Thunderbolt chip is powered (XPSSMC's tb-state) and whether link power saving is on
    (-itlwmaspm). Read when the line is written; no timer of its own. XPSSMC Monitor 2.9.13.
  - fan1: the fan icon is four broad blades and a hub, without the ring that closed up at menu bar size (menu bar and pane).

Older macOS next to Sequoia and Tahoe (osv1, 22 Dec 2026)
  Install XPS EFI > Advanced > Also Start > Older macOS adds what one older version needs: 14 Sonoma, 13 Ventura, 12 Monterey,
  11 Big Sur, 10.15 Catalina, 10.14 Mojave or 10.13 High Sierra. In Terminal several work at once, if the EFI partition has the
  room: XPSSMC_OLDOS=ventura,bigsur ./install-xps-efi.command. None takes them off again. Every entry has a kernel range, so
  macOS 15 and 26 start exactly as before. It adds the Intel Wi-Fi driver built for that version (AirportItlwm 2.3.0), the
  Bluetooth injector up to 11, -igfxsklaskbl up to 12 (the graphics run as Kaby Lake, as on 13 and later), the Wi-Fi family
  on 10.13-10.15, and XPSSMC and the card reader driver built for 10.13 and 10.14. For 10.13 to 10.15 it also lowers OpenCore's
  APFS minimum (UEFI > APFS) to that version, or its disk would not show in the start-up picker; None puts the old value back.
  A new pick replaces the one before. Sources and licences of these drivers: kexts/older/SOURCES.txt in the installer.
  Sierra (10.12) is left out: Apple's NVMe driver there can't use a normal SSD, and patching it risks the data on the disk.
  Not tested on the laptop yet.

What is on the EFI-XPS9550-READY disk image
  EFI/        the 20 Nov booting EFI with four changes only:
              - RealtekCardReader.kext 0.9.40 (FireWolf 0.9.8 + DMA through the reader's own IOMMU domain), enabled
              - RealtekCardReaderFriend.kext 1.0.6, enabled
              - XPSSMC.kext 1.0.0 (companion: wake count, SD reader check at start / sleep / wake), enabled
              - boot-args + "-iosd3v3 rtsxdcib=200"; NVRAM xpssmc-config / xpssmc-opencore
  USB Installer Maker/   makes a macOS 15 / 26 installer stick for this laptop: downloads the installer from Apple, puts
              this EFI on the stick and this whole folder on its Extra Data partition
  Extras/     XPSSMC.app, XPSSMC.prefPane, install-xps-extras.command, install-xps-efi.command, collect-xps-logs.command

SD card reader: why 0.9.40
  The XPS boots with AppleVTD on (include-all DMAR, DisableIoMapper false). AppleVTD gives each PCI device its own
  IOMMU domain. The card reader driver created its DMA commands without a mapper, so they were mapped through the
  system mapper: the bus addresses it gave the chip were not valid in the reader's domain, the host command buffer
  and every data transfer went nowhere, and a card never mounted ("Loads, card never mounts"). Wi-Fi had the same
  problem and the same fix (itlwm "ItlwmDMAMapper = device"). 0.9.40 asks IOMapper::copyMapperForDevice() for the
  reader's mapper and builds every IODMACommand with it. The kernel log says which mapper it got:
      RTSX: DMA mapper for the card reader: <class> ...
  The 0.9.36 working tree (register-by-register commands, pull tables, OCP off) is untouched in
  ../RealtekCardReader; 0.9.40 starts from the clean 0.9.8 source so the only change is the mapper.

Build (on a Mac with Xcode): double-click build-xps.command. It builds the four products into build/out and runs
tools/make-xps-efi.py, which writes ../EFI-XPS9550-READY.zip. Source EFI (read only): ../20nov26opencoreefi/efi.

Install on the XPS: open the disk image, run Extras/install-xps-efi.command, restart, then Extras/install-xps-extras.command.
  The installer patches the EFI that is already on the XPS's EFI partition, in place: it copies in only
  RealtekCardReader.kext, XPSSMC.kext (and RealtekCardReaderFriend.kext if the partition has none) and edits only
  those three Kernel > Add entries, boot-args and xpssmc-config in that config.plist. Bluetooth, Wi-Fi and every
  other kext, table and setting on the partition stay exactly as they are. It backs the whole EFI folder up to
  ~/XPSSMC-EFI-backups first and asks y/N. The full EFI/ on the disk image is for reference or a fresh install only.

Test: insert a card -> it mounts. Pane > SD Card shows the link, driver, DMA mapping and card. If it does not mount,
run Collect Logs right away (kernel-sd.txt has the RTSX / AppleVTD lines).
Rollback: the backup folder, or re-disable RealtekCardReader in config.plist.

Thunderbolt: not touched.

20 Nov, second round
  Logs 13:07 (first card insert with 0.9.40): the driver attached at boot, then at the insert RP02 reported the
  link down and presence lost; IOPCIFamily removed the reader ("dead child 10ec:525a") and RP02 kept flapping
  (thousands of hot-plug interrupts) until restart. So the card never got as far as the driver's card code.
  The release driver logs nothing, so the next step is the DEBUG build:
  install-xps-efi.command now asks: 1 Release, 2 Debug, 3 Keep.
    Debug   = OpenCore 1.0.9 ebea824 DEBUG (what the XPS already boots) with a log file on the EFI partition,
              verbose boot, DebugEnhancer IOLog routing, the DEBUG card reader driver (every card step logged).
    Release = OpenCore 1.0.9 ebea824 RELEASE (from builds.dortania.org, sha256 647cb6ba...), logging off.
    Only OpenCore files that are byte-for-byte one of those two builds are swapped; nothing else is touched.
  XPSSMC 1.1.0 watches the reader every second, logs the moment it drops off the bus, and masks RP02's hot-plug
  interrupts if it keeps flapping 10 s after the reader went (boot-arg -xpssmc-nostormguard turns that off).

20 Nov, third round: Thunderbolt groundwork and the button installer
  Install XPS EFI.app (Extras, and /Applications after install-xps-extras.command; the pane's Install EFI button
  opens it): Install... -> Normal or Troubleshooting -> (Troubleshooting: Thunderbolt test buttons yes / no) ->
  the list of changes -> Install -> Restart Now / Later. "Put Back a Saved EFI..." lists the backups and restores
  one. Only macOS's own password box asks for typing. It runs tools/install-xps-efi.command from inside the app.
  Thunderbolt (read only unless -xpssmc-tbtest): XPSSMC 1.2.0 publishes tb-status / tb-state - RP15 link, bus
  range, Alpine Ridge 1576, NHI 1575 and Type-C xHCI 15b5 with their drivers, the force-power pin (\_GPE.TFPS),
  IOThunderboltController count - and logs every change, before sleep and after wake. With -xpssmc-tbtest an
  administrator can run \_SB.TBFP(1) / TBFP(0) and an RP15 rescan from the pane's Thunderbolt tab. Collect Logs
  adds thunderbolt/: ioreg of those devices, System Information Thunderbolt + USB, kernel lines, and the
  Thunderbolt parts of the config on the EFI partition (SSDT-NHI / TB3 / TBFP / TBWA / SLEEP / GPRW, blocks).

20 Nov, fourth round (XPSSMC 1.3.0, app / pane / installer 2.7)
  SD reader, logs 13:38 (Debug EFI): the card now initialised (SanDisk SU16G, 16 GB, high speed, 4-bit), its media
  was published and two 512-byte DMA reads of block 0 worked. The third DMA read never finished (BIPR 80010000:
  command done, no data done), timed out after 10 s, and 75 ms later the reader fell off the bus (RP02 link down,
  then the flapping). XPSSMC 1.1-1.2 never noticed: IOPCIFamily answers config reads of a dead nub from its shadow
  copy, and the reader's own link status has no DLLLA bit. 1.3.0 takes both from RP02, logs both ends' power
  management registers, and the SD Card tab has two tests: Power Saving Off (L1 substates, ASPM, clock PM, LTR off
  on the reader and RP02 until restart - press it, then insert the card) and Reset Reader (RP02 Link Disable /
  retrain, then a rescan) for when it has fallen off.
  Keyboard & BIOS tab: keyboard backlight level and timeouts (Dell SMBIOS call 4/11 through \_SB.AMW0.WMBA, what
  Linux dell-laptop uses), and the BIOS settings of kext/xps_bios.h that this BIOS's token table has (Function keys,
  Fn Lock, USB PowerShare, wake, lid switch, SpeedStep, C-states, Turbo, Hyper-Threading, VT-x / VT-d, fans override,
  Wi-Fi / Bluetooth / camera / microphone / SD, Thunderbolt and its security level, Fastboot, POST time). Written
  straight into the BIOS like BIOS setup would; most apply at the next start. Secure Boot, boot mode, SATA mode, TPM
  and the like are left out on purpose.
  Power & Cooling: Fan control Automatic / Low / High (SMCDellSensors' F<n>Md / F<n>Tg keys, written by XPSSMC;
  automatic again at 90 C package, on sleep and at restart); battery charge mode (Standard, ExpressCharge, Primarily
  AC, Adaptive, Custom) and custom start / stop limits (BIOS tokens 0341-034A), adapter watts, and on macOS 11+ the
  real mAh (AppleRawMaxCapacity), cells and serial in the Debug view.
  Keys: PrtScr (VoodooPS2 e037 -> F13) opens the pane; Fn + PrtScr (EC -> \_SB.HIDD event 8, enabled by XPSSMC
  calling HDSM(1)) switches Wi-Fi on / off with CoreWLAN, with the on-screen display. The one from _WAK after a wake
  is ignored. Menu bar: Keyboard Light and Fans submenus, no Lock Screen.
  Install XPS EFI.app is now one window: Normal / Troubleshooting, the Thunderbolt test switch, Also install (menu
  bar app, pane, this installer), a progress bar with the step being done, the plan and result, Restart Now; saved
  EFIs are put back from the same window. Commands of XPSSMC no longer need root (Thunderbolt ones still need
  -xpssmc-tbtest).

20 Nov, 15:00 (XPSSMC 1.3.2, RealtekCardReader 0.9.41, app / pane / installer 2.7.2)
  SD reader, logs 14:35 / 14:44: the same every time - card set up, then three 512-byte reads of block 0: the first
  takes 10 ms, the second 0.1 ms, the third never finishes (BIPR 80010000), 10 s timeout, the reader drops off the bus.
  0.9.8 sent the read command on its own (CMD17 via runSDCommand) and only afterwards armed the chip for the data
  (SD_TM_AUTO_READ_3); a card that starts sending before the chip is ready leaves it waiting for a start bit that has
  gone. Linux's sd_read_long_data has the chip send the command itself and take the data straight after it
  (SD_TM_AUTO_READ_2, command in SD_CMD0-4, response type in SD_CFG2). 0.9.41 does that for single- and multi-block
  reads (CMD12 after a multi-block read is unchanged). Writes are unchanged (the host sends the data after the
  response, so there is no race).
  XPSSMC 1.2-1.3.1 never found RP02 (the reader's service-plane parent is the IOPCI2PCIBridge driver, RP02 is its
  provider), so link state, the watch, the storm guard, Power Saving Off and Reset Reader did nothing. 1.3.2 walks the
  providers (or takes 8086:a111). The watch / storm guard rest during sleep and for 30 s after every wake.
  Keyboard light on this BIOS: levels 0, modes 0141 = Off, 50 %, 100 % as mode bits; Dim and Bright now map to them.
  Fn + F10 shows on screen (Dell WMI event -> XPSSMC -> menu bar app). Project (Fn + F8 = Win + P = Option + P)
  opens Displays settings. Play / pause / next / previous show on screen (macOS asks once for Input Monitoring;
  volume and brightness keep macOS's own display).
  On-screen display: macOS 26 gets a glass pill at the top right (NSGlassEffectView), macOS 11 - 15 the frosted
  square low in the middle; both follow Light / Dark.
  Pane: lightning bolt for Thunderbolt, tool tips in plain words on every setting, one On / Off pop-up per BIOS card,
  checkboxes lined up, Debug view Overview: fans + level, keyboard light, charging, keys / wakes, XPSSMC / tokens /
  BIOS settings, SD reader, Thunderbolt, last change.
  Installer: extras installed as root and checked file by file (diff -r), old copies in /Library/PreferencePanes
  removed, System Settings quit first, the menu bar app started through its login item and checked running;
  Restart in its own window; BUILD.txt in the payload (shown in the window); build-xps.command keeps
  /Applications/Install XPS EFI.app on the latest build (the pane's Install EFI button opens that one).
  15:05: the pane opens in Simple view by default (switched once for an earlier saved choice); Simple view has Fan control and the keyboard light.

20 Nov 2026, 15:40 - XPSSMC 1.3.3, RealtekCardReader 0.9.42, XPSSMC Monitor / pane / installer 2.7.4
  SD card: the 15:08 logs show RP02 AER "Malformed TLP" during the card's first reads, then the third read never
  completes and the reader drops off 10 s later (the DMA timeout). IOPCIFamily set the reader's Max Payload Size to
  256 bytes (DevCtl 2030) but left RP02 at 128 (DevCtl 0000): every reader DMA write over 128 bytes is malformed for
  RP02 and never reaches memory. Linux sets a device to its bridge's size (pci_configure_mps). 0.9.42 does the same at
  start and before re-initializing after a wake ("RTSX: XPS: Max Payload Size ..."); XPSSMC 1.3.3 checks it every
  second as a safety net ("SD Max Payload Size ...", property sd-mps). Sleep, wake and hibernation are untouched.
  Power Saving Off asked while the reader is off the bus is now done when it comes back (no more refusal).
  Pane: XPSSMC's own answer is shown when it says no (no more "needs XPSSMC 1.3.0").
  Keyboard: SSDT-PS2K is now the XPS 9550 map (XPSSMC/ssdt; installed into EFI/OC/ACPI by the installer, checked).
    The stock Dell-Keys profile it replaces swapped icons and F-keys (Play gave F4, Fn+F1 Mute, brightness codes F11 /
    F12). Now every key does what is printed on it; Fn + Esc (the keyboard's Fn lock) swaps icons and F1-F12.
    Project (Win+P macro) -> F18 -> Displays; Search (Win+S / Win+Q macro) -> F19 -> Spotlight (the user's own
    Spotlight shortcut, typed by the menu bar app: needs Accessibility once). Cmd+P / S / Q stay Print / Save / Quit
    (the macros only match within 25 ms). PrtScr -> pane, Fn + PrtScr -> Wi-Fi as before. Modifiers and the
    Application key are unchanged. The Dell Fn key never reaches macOS (the keyboard handles it).
    Debug view, Keyboard & BIOS: "Log Keys 30 s" (XPSSMC key-log -> VoodooPS2 LogScanCodes) to see what a key sends.
    Screenshot shortcuts: the menu bar app reads Keyboard Shortcuts (28-31, 184) and the pane says if any are off.
  OSD: slides / fades with Core Animation (no timer ticks; one one-shot timer; nothing runs while hidden), Liquid
    Glass regular style (follows Clear / Tinted, Light / Dark, Reduce transparency), ink follows the glass's own
    appearance. The display brightness is no longer read by the menu bar app every 0.5 s.
  15:55 (15:47 logs: the SD card mounts, sleep / wake with it, power saving on / off works): Monitor 2.7.5 - the
  Spotlight shortcut was a bare F9 (the old way the search key reached it); now that the search key arrives as F19 it
  goes back to Cmd + Space once (SpotlightKeyRestored), so F9 is a function key again. Owner's macOS Modifier Keys:
  Alt = Command, Win = Option (the keyboard map leaves VoodooPS2's modifiers alone).
  16:00: Cmd + Shift + 3 / 4 / 5 root cause - the EFI's VoodooPS2Controller 2.3.7 is the DEBUG build, whose keyboard
  plug-in eats Left Alt + 0-9 (a test feature: hold Alt and type an ADB key code). The owner has Alt as Command in
  macOS, so every Cmd + digit shortcut died (key log: "4=0, 0=80 down"). The installer now swaps in the RELEASE build
  of the same version (XPSSMC/thirdparty, checked; only if the partition has VoodooPS2) and make-xps-efi.py puts it
  into the zip EFI.
  16:10: Install XPS EFI 2.7.5 - one button. "Install Everything" asks for the password once and runs the EFI install
  and then the extras in one root run (the extras only when the EFI part worked); five steps are ticked off on screen
  (check, save, install EFI, app + pane, restart), one progress bar for the whole run, the summary and every replaced /
  checked file in Details, then the Restart window. Options (Normal / Troubleshooting, what to install) sit below,
  marked "fine as they are". No separate plan step any more.

20 Nov 2026, 16:15 - Thunderbolt work starts (XPSSMC 1.3.4, installer / pane / Monitor 2.7.6)
  Installer: "Thunderbolt" pop-up instead of the old test-buttons box - Off (everyday), Test stage 1 (watch: firmware
  trace SSDT-TBDBG + -xpssmc-tbtest, Apple driver still blocked), Test stage 2 (stage 1 + AppleThunderboltNHI allowed).
  Defaults to the stage the Mac runs now. install-xps-efi.command XPSSMC_TBSTAGE=0/1/2 sets the ACPI entry, the
  Kernel > Block entry and the boot-arg, and checks them on the partition.
  SSDT-TBDBG: Dell's DSDT is Intel's Thunderbolt reference ASL and calls ADBG () at every step (_E42 hot-plug
  handler, TINI / OSUP mailbox, NTFY, PGWA, WSUB); ADBG forwards to \MDBG only if it exists. The SSDT adds \MDBG
  (64-entry ring \MDBP, counter \MDCN; no _OSI - the config's XOSI would say no to "Darwin"). XPSSMC 1.3.4 reads it
  every second while awake: kernel log "XPSSMC: ACPI: ...", property tb-acpi (Thunderbolt tab, Firmware trace).
  BIOS now (15:52 logs): Thunderbolt On, Security No security, Boot support On, Pre-boot modules On; with nothing in
  the port RP15 stays at link 1021 (x2, 2.5 GT/s, no data link) - the controller is off until something is plugged.
  16:15 pane (from the owner's screenshots) separator was a mis-encoded byte (showed "â"); fan bar
  narrower so both rpm fit; Thunderbolt rows renamed to fit (Thunderbolt (NHI), Type-C USB, Apple driver); the
  power-saving box shorter; SD tab text says the reader works now; Sound note no longer talks about VoodooHDA / 10.6;
  processor line "i7-6700HQ · 4C / 8T"; Last command has the full text as its tool tip.
  16:25: 16:11 logs had no plug test yet and XPSSMC 1.3.3 (the Thunderbolt-stage build was not installed yet); the
  kernel log was 98 % RealtekCardReader DEBUG lines (register dumps), which pushed XPSSMC's lines out. The installer
  now keeps the RELEASE card reader driver in Troubleshooting mode too (XPSSMC_RTSX_DEBUG=1 for the old way).
  XPSSMC 1.3.4 also logs, once at start: "keyboard map: ..." (PS2K's RMCF has the XPS map? property kbd-map - the
  RELEASE VoodooPS2 publishes no "Merged Configuration", so the pane said "VoodooPS2 not found") and
  "Thunderbolt firmware settings: TBTS, TBSE, NOHP, SOHP, TNAT, CF2T, CPGN, FPAT/FPEN/FPGN/FPLV" (GNVS: whether the
  firmware reports hot-plug by Notify or SMI, the GPE pad, the force-power GPIO). Pane Keyboard & BIOS: key text
  tighter.

20 Nov 2026, 16:45 - permissions that stay, Thunderbolt stage 2 (hot-plug room), rescue USB (XPSSMC 1.3.4,
Monitor / pane / installer 2.7.7)
  Signing: build-xps.command makes a local self-signed code-signing certificate once ("XPSSMC Local Code Signing",
  login keychain, openssl + security import) and signs the menu bar app, pane and installer with it; macOS ties
  Accessibility / Input Monitoring to that identity, so they stay allowed from build to build (ad-hoc signatures
  changed every build: the switch stayed on in Settings but belonged to the old copy). Falls back to ad-hoc. macOS
  may ask once to let codesign use the key ("Always Allow").
  Menu bar app: asks for Input Monitoring and Accessibility at start, publishes the state every 5 s (prefs PermInput,
  PermPost, PermLogin, PermApp), menu "Permissions & Setup...": what is missing, Open Privacy Settings, Reset and Ask
  Again (tccutil reset ListenEvent / PostEvent / Accessibility org.xpssmc.monitor, then a fresh process asks again),
  and it repairs the login item (missing, or for another copy) unless it was turned off on purpose. Pane System tab:
  "Permissions & Setup" rows + Check and Fix... (distributed notification org.xpssmc.monitor.setup; starts the app if
  it is not running).
  Thunderbolt stages are now 0 off / 1 watch / 2 hot-plug / 3 Apple driver. Stage 2 adds SSDT-TBHP: "PCI-Thunderbolt"
  on RP15.PXSX (RP15 has its own _DSM). IOPCIConfigurator (IOPCIFamily 151.5 source) makes a bridge under the host
  bridge whose device-tree entry, or one under it, has that key a kPCIHotPlugTunnelRootParent and gives it the
  maximum bus number and memory ranges - without it RP15 keeps its one bus (3-3) and a Ridge that powers up for a
  plugged device has nowhere to go. The switch becomes the tunnel root, its first downstream bridge (NHI) static, the
  rest tunnels. Devices under a tunnel only get drivers whose personality says IOPCITunnelCompatible: XPSSMC's
  Info.plist now carries an AppleUSBXHCIPCI personality for 8086:15b5 with IOPCITunnelCompatible (probe score 4000,
  the same power keys as Apple's SPT personality); the USBPorts Type-C map still merges onto it.
  Rescue USB: installer "Make Rescue USB..." / install-xps-efi.command rescue <volume>: the EFI on the partition now,
  Thunderbolt tests off, onto an MS-DOS (FAT32) external stick (an EFI folder there is kept as EFI-old-<date>);
  checked (BOOTx64.efi, kexts, config). Boot it with F12 at the Dell logo.
  The pane's Thunderbolt tab shows the test stage this boot runs (tb-tables: TBDBG / TBHP).

20 Nov 2026, 17:20 - Type-C USB works; wake fix; ACPI names that evaluate; stage 2 that loads (XPSSMC 1.3.5,
Monitor / pane / installer 2.7.8)
  16:43 / 16:50 logs: for the first time USB-C sticks enumerate and mount on the Type-C xHCI (8086:15b5 behind the
  Alpine Ridge): USB 2 at 480 Mb/s and a SanDisk at 5 Gb/s (UAS), plug and replug, stage 1 and stage 3. RP15's native
  PCIe hot-plug does it (bus range grows from 3-3 to 7-11 by itself). Pulling the stick: the ICM removes the xHCI
  at once (AppleUSBXHCIPCI "system error", recovery fails) and powers the Ridge off ~5 s later; macOS then tears it
  down and the next plug works again.
  17:05 log: after a sleep with a stick in, the xHCI came back "controller not ready" and nothing on the port worked
  until a restart. Root cause: Dell's RWAK stops at \_SB.PCI0.SAT0.TFGF = One (TFGF is in no table macOS has:
  AE_NOT_FOUND, "Method parse/execution failed [\RWAK] [\ZWAK] [\_WAK]") on EVERY wake, so Thunderbolt TINI (OS up)
  and Signal (WFEV) never ran - _E42's Wait (WFEV, forever) then swallows the next hot-plug - and _WAK's NWAK / SWAK /
  WAK and SSDT-SLEEP's POFF were skipped too. New SSDT-TFGF.aml (every boot, installer and zip EFI enable it) only
  defines TFGF; acpiexec: RWAK and _WAK now run to their end.
  AppleACPIPlatform's evaluateObject () did not take XPSSMC's absolute names ("\\_SB.TBFP", "\\MDCN", GNVS fields,
  "\\_SB.PCI0.LPCB.PS2K.RMCF", "\\_GPE.TFPS": 0xe00002c2 / "?"), so the keyboard-map check said "stock profile", the
  firmware settings and the ACPI trace were empty and force power never ran. 1.3.5 finds the device in the
  IOACPIPlane by its path (acpiDev) and evaluates a plain name on it: RMCF on PS2K; force power through Dell's
  Thunderbolt WMI device \_SB.WMTF (WMTF (0, 1, {on}) -> TBFP, the interface Linux's intel-wmi-thunderbolt uses);
  SSDT-TBDBG keeps the trace ring in \_SB.AMW0 (XDCN / XDBP, \MDBG stays at the root for ADBG) and adds XTGN (the
  Thunderbolt GNVS settings) and XTFP (\_GPE.TFPS). The watch line says "not responding" for a controller that reads
  0xFFFF (found by registry IDs now).
  SSDT-TBHP did not load (Dell's RP15.PXSX already has a _DSM, Intel's Wi-Fi one: AE_ALREADY_EXISTS). Stage 2+ now
  also enables the ACPI patch "RP15.PXSX._DSM to XDSM" (Base \_SB.PCI0.RP15.PXSX._DSM, _DSM -> XDSM, DSDT, Count 1);
  SSDT-TBHP answers Apple's UUID with PCI-Thunderbolt and passes every other call to XDSM; XTHP marks it loaded.
  acpiexec with the renamed DSDT: both tables load, Apple UUID -> {"PCI-Thunderbolt", 1}, Intel UUID -> Dell's.
  Installer adds / toggles / verifies the patch with the table, rescue turns it off, xpssmc-config now ends with
  "Thunderbolt stage N" (the pane shows stage 3 even before the driver starts).
  Firmware notes: _E42 calls itself after "OS_Up_Received" and the inner call dies on its own OperationRegion SPRT
  (AE_ALREADY_EXISTS) - harmless (the outer call had released OSUM and only returns), left alone.
  Power adapter: macOS's 60 W (System Information, AdapterDetails) is VirtualSMC SMCBatteryManager's fixed ACID
  stand-in (family 0xBA, serial 0x453CBE, 60 W) - ACPI only says "plugged in". The Dell EC / BIOS read the real
  adapter (130 W) themselves; the pane now says "connected (its watts are not reported)".
  Custom charge limits: Dell's BIOS range is start 50-95 %, stop 55-100 % (5 apart) - same in Windows / Linux
  dell-laptop; the pane's tooltips say so.
  Collect Logs: parallels/ (Parallels version, dispatcher USB settings, its log lines about USB / capture, IOUSB
  tree), more Type-C lines (enumerate / terminate, hardwareException, _E42, ACPI errors), sleep log keeps ACPI
  errors, config-tb shows the PXSX._DSM rename.

20 Nov 2026, 18:10 - wake fix confirmed; Type-C after sleep; stage 2 rename that applies; ACPI lookup fixed (XPSSMC 1.3.6,
Monitor / pane / installer 2.7.9)
  17:39 / 17:48 / 17:55 / 18:00 logs (1.3.5): SSDT-TFGF works - no RWAK / ZWAK / _WAK errors on wake, the trace shows
  _WAK -> TINI "Cmd acknowledged" -> End-of-TINI, then _E42 runs after wake, and unplug / replug after a sleep now
  enumerates (5 Gb/s) - before, the port stayed dead until a restart. Firmware settings now readable: TBTS 1, TBSE 0xF
  (RP15), NOHP 1, SOHP 1 (BIOS SMI on hot-plug, "TBT SW SMI" in every _E42), TNAT 0, CF2T 0, FPAT 0 (PCH GPIO),
  FPGN 0x1060010, FPLV 1. Cold boot with a device in: RP15 up at boot (bus 6-10), xHCI and device enumerate.
  Still open: a device left plugged in over a sleep - macOS puts the 15b5 xHCI in D3, the ICM drops it, after wake its
  bridge has no link ("pci restore no link"), "controller not ready" until unplugged. 1.3.6: 7 s after a wake, if
  RP15's link is up and that xHCI reads 0xFFFF, XPSSMC resets the port like an unplug: Link Disable 1.5 s (IOPCIFamily
  removes the Ridge), link on, then Dell's "OS up" (\_SB.AMW0.XTIN in SSDT-TFGF 1360 = TINI under OSUM; acpiexec with
  TBSE 0xF / TBTS 1: returns 1, twice). Boot-arg -xpssmc-notbwake turns it off; pane Thunderbolt "Reset Port"
  (tb-reset) does it by hand.
  acpiDev () 1.3.5 started at the registry root, but "IOACPIPlane:/" is the registry root's child in that plane: PS2K
  (keyboard map "stock"), RP15.PXSX (TBHP marker) and WMTF (force power "not found") were never found. 1.3.6 walks from
  the plane root, then the registry root, then tries the IOACPIPlane path itself.
  SSDT-TBHP still did not load: OpenCore "failed to find base \_SB.PCI0.RP15.PXSX._DSM" (that _DSM is in a Scope block
  of its own). The rename is now by bytes: Find "RP15PXSX" 14 46 13 "_DSM" (15 bytes, once in this DSDT), Replace
  ...XDSM, no Base; installer replaces the 1.3.5 entry (found by its Comment), rescue / make-xps-efi likewise.
  Parallels 26.5 (log): connecting the SanDisk to "Windows 11 (1)" - Parallels unmounts it (20 s), then ConnectUsb ends
  PRL_ERR_TIMEOUT after 60 s; same since 11 Nov. Host side: no kernel error; the Virtualization-framework capture probe
  fails (VZErrorDomain -6) only for the internal Bluetooth / webcam. Collect Logs now also takes the VM's own
  parallels.log (VMs from the dispatcher config / ~/Parallels, not under Desktop / Documents) and com.apple.usb capture
  lines. The Type-C xHCI has locationID 0 (no ACPI node), so its devices are 0x00x00000.
  18:00 log: Apple's Thunderbolt 3 to Thunderbolt 2 adapter enumerates only as its USB device on HS01 (no NHI, nothing
  behind 8:1) - nothing tunnelled without a Thunderbolt 2 device behind it.
  18:15: pane Thunderbolt tab - the "Firmware trace" line's tooltip shows the firmware's Thunderbolt settings
  (tb-firmware) and the last USB-C port reset (tb-reset). Collect Logs: parallels/tcc-log.txt (which privacy services
  Parallels asks for and the answers).
  18:25: XPSSMC 1.3.6 watch line ends "PCI-Thunderbolt seen / not seen, tunnel bridges N" (IOPCIFamily's own lookup:
  copyProperty on RP15's ACPI node, device-tree plane, recursive - exactly what IOPCIConfigurator does) and marks the
  xHCI "tunnelled"; properties tunnel-bridges / pci-thunderbolt / xhci-tunnelled; the pane's Test stage row says
  "macOS: tunnel, USB-C tunnelled" when stage 2 took. IOPCIFamily 151.5: bridges (IOPCI2PCIBridge) are exempt from
  IOPCITunnelCompatible; tunnel downstream bridges with DLL-active reporting get link-change MSI (1576 not excluded);
  boot defer only with kIOPCIConfiguratorBootDefer (not set by default).

20 Nov 2026, 18:35 - stage 2 loads and takes; XPSSMC as the Ridge's hot-plug helper (still 1.3.6)
  18:22 log (stage 2, 1.3.6): the byte rename applied (OpenCore "Applying 15 byte ACPI patch"), SSDT-TBHP loaded,
  keyboard map "XPS 9550 (SSDT-PS2K)", WMTF force power 0x0. IOPCIFamily took the Thunderbolt path at boot: RP15
  supportsHotPlug 50 (tunnel root parent, bus 6-245), Ridge 49, 7:0:0 static (NHI), 7:1:0 / 7:2:0 tunnel (48) with
  link interrupts; the Type-C xHCI tunnelled on XPSSMC's personality (location 0x20000000 now). Unplug: 7:2:0 link
  down -> xHCI removed cleanly. But: replug (7:2:0 link up again) and the wake probe found no xHCI, and RP15's own link
  changes (force power reset the Ridge, Ridge off / on) went unseen - a tunnel root parent gets no link interrupts.
  Stage 1 is the mirror image (RP15 seen, the Ridge's bridges not). New in XPSSMC: a hot-plug helper - every second,
  awake, the DLL-active bit of RP15 and of each 1576 downstream bridge; 3 s after a change, if the link is down but a
  device is still listed below, or up with none (or one reading 0xFFFF), kernelRequestProbe on that bridge (up to 3,
  3 s apart). After wake every port is checked again. -xpssmc-notbagent turns it off. Wake port reset now at +10 s
  and also when the xHCI answered before sleep and is not listed after.
  The pane's "PCI-Thunderbolt" check now also counts IOPCIFamily's tunnel bridges (its own lookup said "not seen"
  while IOPCIFamily had clearly found the key).
  Installer: real plutil -replace on an array item inserted (three rename entries); now all of ours are removed
  and one is inserted (mock-tested: 3 -> 1).
  Shift-Cmd-3 / 4 / 5 confirmed working (RELEASE VoodooPS2 + SSDT-PS2K).

20 Nov 2026, 18:50 - stage 3 log: helper works, stage 2/3 replug does not publish (still 1.3.6)
  18:37 log (stage 3, one rename entry now): adapter unplugged -> 7:2:0 down, xHCI removed; firmware "Dev gone /
  Disconnect"; the helper saw RP15 up with the Ridge not answering and asked for a scan: IOPCIFamily removed the dead
  Ridge, the next scan found it again (6:0:0, 7:0-2:0, xHCI 8:0:0) - but published nothing: "configOp:<-probe: RP15,
  pm 0" (RP15 had idled to power state 0 with nothing below it; the native stage-1 path shows "pm 2"), and the
  re-found bridges came back without the tunnel flags (supportsHotPlug 0). Helper now calls makeUsable () on a
  bridge before asking for a scan when its link is up. Force power on (WMTF) resets the Ridge (link drops), so it is a
  test only. No AppleThunderboltNHI: the NHI never powered (nothing Thunderbolt connected - the TB3->TB2 adapter
  alone shows only its USB device).
  Installer Thunderbolt menu says what each stage is good for now: stage 1 best for USB-C; 2 / 3 experimental
  (replug can fail).

20 Nov 2026, 19:20 - XPSSMC 1.4.0 / apps 2.8.0: stage 4 "Apple Thunderbolt" (NHI + Apple's driver as connection manager)
  Owner. log (stage 3): the root cause of "the Ridge never comes back" - when the Ridge drops (nothing plugged, force
  power off: Dell's ICM powers it down ~5 s after the last cable goes), IOPCIFamily powers RP15 off
  (RP15::setDevicePowerState(2, 0) -> kConfigOpPaused(shadowed)); every later scan reads the shadow copy (link status
  5021 "nolink") while the real link is up (7023). Also: IOPCIDevice's highest power state is 3 = paused, so the
  makeUsable () of build y would have paused bridges - removed (y was never built).
  XPSSMC 1.4.0:
  - stages 2+: RP15, its bridge driver and the Ridge's upstream bridge get changePowerStateTo (2 = on) while awake
    (again whenever the Ridge is listed again). System sleep still powers them down.
  - helper: a Ridge downstream bridge also counts as "up" when a config read of its secondary bus, device 0, answers
    (the NHI behind DSB0 after force power on); a bridge seen for the first time is checked too (not RP15).
  - stage 4 (SSDT-TBNAT loaded): 2 s after start and after each wake, force power on (WMTF) when it reads off. The
    Ridge resets once; the helper rescans; the NHI (8086:1575) is published.
  - ICM off for Apple's driver: class XPSTBProbe, personality on 8086:1575 with IOProbeScore 900000, probe only
    (never attaches): IOKit probes every candidate before starting any, so it runs before AppleThunderboltHAL. On
    an NHI under SSDT-TBNAT's NHI0 it reads REG_FW_STS (BAR0 + 0x39944); bit 0 clear -> sets bit 1 ICM_EN_INVERT,
    waits 1 s (osy86's ThunderboltReset step, reimplemented: no Lilu, nothing downloaded). XPSSMC also watches the
    NHI's power and does it again at each power-on (wake). Logged "Thunderbolt stage 4: ICM (...): REG_FW_STS
    x -> y"; the NHI gets property xpssmc-icm, XPSSMC tb-icm, the watch line "; stage 4, ICM held off".
    Nothing is written to flash; a power cycle of the controller (shutdown) brings Dell's ICM back.
  - stage 4 skips the after-wake port reset (it sends "OS up" to the ICM).
  - boot-args: -xpssmc-notbnative (none of stage 4's steps), -xpssmc-icmon (force power yes, ICM left alone), -xpssmc-tbsmi (1.4.2: Dell hot-plug SMI kept on).
  SSDT-TBNAT (0x1370): RP15.PXSX > DSB0 > NHI0 (Darwin only), XTNA marker, Apple's NHI callbacks RTPC / MUST / SXFP
  as stubs (nothing powered down), no power-save. Dell's own TB00 / TBTM nodes are in xh_rvp10, which the config drops.
  acpiexec: loads with the DSDT and the other XPSSMC tables, _STA 0x0F for Darwin, 0 otherwise.
  Installer 2.8.0: Thunderbolt menu "Test stage 4 - Apple Thunderbolt"; XPSSMC_TBSTAGE=4 = stage 3 + SSDT-TBNAT
  (mock-tested: 4, 4->3, 4->1, 4->0); rescue stick turns SSDT-TBNAT off. Pane: stage 4 row + ICM state in the tool
  tips. Collect Logs: Apple Thunderbolt classes, AppleThunderboltNHI / IOThunderboltFamily personalities,
  thunderbolt/apple-thunderbolt.txt.

20 Nov 2026, 20:05 - XPSBios.efi 1.0: one BIOS settings tool in OpenCore's Tools

  Found in EFI/OC/Tools: BIOS.efi and FirmwareDump.efi (Rust tools from the earlier opencode / grok work, source lost,
  a fixed list of 29 Setup offsets, 9 of them only "Sleep option 0x5xx", written blind); BIOSRead.efi / BIOSApply.efi
  (byte-identical copies of datasone's setup_var.efi); bios-read.nsh / bios-apply.nsh calling setup_var.efi, which is
  not on the partition; FullDump (an OpenShell copy) whose "dmpstore Setup -s" made 0-byte files (no -guid: Setup is
  AMI's EC87D643-EBA4-4BB5-A1E5-3F3E36B20DA9, 0x126E bytes); IfrDump (a modGRUBShell copy) whose "setup_var -d" never
  wrote an IFR dump. No backup before any write. OpenCore logs "EIST CFG Lock 0": CFG lock is unlocked now.
  XPSBios.efi (uefi/xpsbios, C, clang + lld-link, prebuilt .efi shipped, reproducible): exports the HII database at run
  time and reads the IFR (strings, form sets, variable stores, questions, options, defaults, suppressif / grayoutif)
  - every offset is shown with the firmware's own name and allowed values. Check / Apply (only verified offsets:
  name matches, value allowed; SMBIOS Dell 9550 BIOS 1.14.0 when visible, Setup 0x126E = the forms' size; Y to
  confirm; Setup-backup-NNN.bin first; one SetVariable; read back) / Browse (any setting, hidden ones too, change one)
  / Export (ifr.txt, hii.bin, setup.bin, var-*.bin, bios-check.txt) / Restore. Log: dumps/xpsbios-log.txt.
  QEMU / OVMF: 237 OVMF settings read; with a test form set every path ran (check, apply 6 + 2 refused, browse edit,
  restore byte-identical, export, "check" argument).
  Installer: copies it to EFI/OC/Tools, adds XPS BIOS / XPS BIOS Check / XPS BIOS Export (Auxiliary: Space in the
  picker), switches off BIOS / BIOS Read / BIOS Apply / Full Dump / IFR Dump (files kept). Mock-tested, idempotent.
  First run on the Mac: XPS BIOS Export, then Collect Logs or send EFI/OC/dumps/ifr.txt + bios-check.txt - that gives
  the real names for the 9 unnamed offsets.

20 Nov 2026, 20:20 - stage 4 first logs (19:34) + a panic the boot before: XPSSMC 1.4.1
  Progress: force power on (5.2 s) did not reset the Ridge this time; the helper found 8086:1575 answering behind
  DSB0 (7:0.0) and asked for a scan; the NHI appeared as NHI0 (SSDT-TBNAT's node) and Apple's stack started:
  AppleThunderboltGenericHAL (status 0), AppleThunderboltNHIType3, IOThunderboltController, rings allocated.
  But REG_FW_STS read 800001a1: bit 0 = ICM_EN (Linux icm_firmware_running) - Dell's ICM is RUNNING. 1.4.0 used
  ThunderboltReset's test ("bit 0 set = already disabled") and left it alone. Result: no root switch
  (IOThunderboltLocalNode / Port never registered; System Information "No drivers are loaded"), the Type-C xHCI died
  as Apple's driver started (adapter plugged in from power on), and the boot before PANICKED: page fault in
  IOEventSource::closeGate from IOThunderboltConnectionManager::configurationThreadDone (IOThunderboltFamily 9.3.3).
  The "hold the power button" was that panic: the Debug EFI's debug=0x100 leaves the panic text on screen instead of
  restarting.
  1.4.1: a running ICM is stopped the documented way - Linux icm_firmware_reset () with ICM_EN_CPU left clear (osy86:
  "masking out REG_FW_STS_ICM_EN_CPU"): CIO_RESET_REQ, ICM_EN_INVERT, then the Alpine Ridge CIO reset (switch config
  0x50 bit 9 through the PCIe-to-CIO mailbox in the upstream bridge's vendor-specific extended capability, Linux
  pcie2cio_write), then up to 3 s for bit 0 to clear. Logged step by step ("REG_FW_STS x running -> ... stopped" or
  "still running"). If it does not stop, XPSTBProbe ATTACHES to the NHI (score 2000000) so Apple's driver does not
  start - no panic, the xHCI is left alone. -xpssmc-tbapple: start Apple's driver anyway.

20 Nov 2026, 20:40 - the 19:34 and 18:44 logs read again: XPSSMC 1.4.2, SSDT-TBDBG 1.4.2, app / pane / installer 2.8.1
  Found: every Dell software hot-plug SMI killed the Ridge for macOS. _E42 ("Dev Present") with SOHP 1 sends SMI 0xBC
  ("TBT SW SMI") before it notifies RP15. 19:34 (stage 4): force power on at 5.24 s, _E42 + SMI at about 8.2 s, the
  Type-C xHCI (9:0:0) read ffff at the very next config access (8.2406 s), its driver failed at 11.39 s
  ("disconnected"), IOPCIDeviceDeadOnRestore. 18:44 (stage 3): the whole Ridge went after the first SMI (49.4 s) and
  after each later one. With the stage 1 log (RP15's bus range 3-3 -> 7-11 by itself) this is the firmware's SMM
  re-enumerating the Ridge behind macOS.
  Not causes (read wrong at first): "PM waiting on pmDriverCallout(0x2) to NHI0 (2000 ms)" is IOPCIFamily's 2 s
  restore wait for the dead xHCI; Apple's "Thunderbolt 255 PCI - LS=0x7023 ... RT=0xffffffff" is its dump of RP15
  (link up), not a dead NHI. Boot B was ~6 s slower (root mounted 8.3 s vs 2.4 s) with -v -liludbgall msgbuf
  -dbgenhiolog -dbgenhdbg added; XPSSMC's 1 s timer kept time through it, so not SMM. The ICM ran in both boots (1.4.0
  left it on; 1.4.1 stops it).
  1.4.2:
  - Stages 2+: SOHP 0 at start and after every wake (SSDT-TBDBG's new XSOH), so _E42 only notifies RP15 and macOS
    numbers the buses. Stage 1 keeps the SMI. Boot-arg -xpssmc-tbsmi keeps it in every stage. Property tb-smi, the
    pane's firmware tooltip, and "; Dell hot-plug SMI off" in the watch line.
  - Test stages: "Thunderbolt buses (...)" - RP15 and each Ridge bridge as the hardware has them (primary /
    secondary-subordinate bus, memory window, command, link), macOS's own numbers (pcidebug) beside them, the listed
    device and what answers at the secondary bus. 4 s after start, right after a Dell SMI, 2 s after each _E42, and
    when a listed device stops answering. At most 30 per boot.
  - The helper also catches a listed device that stops answering while its bridge's link stays up (it rescans).
  - The ICM step after the NHI powers on runs in a thread call that acknowledges the NHI's power change itself (the
    power-management thread no longer waits up to 8 s in XPSSMC).
  - Collect Logs: thunderbolt/xpssmc-tb.txt - XPSSMC's Thunderbolt lines from the message buffer (the unified log
    did not have them).
  Parallels (same zip): macOS saw the SanDisk at SuperSpeed; Parallels unmounted it and 21 s later logged "User have
  not autorized access to USB Device" (connect -591): its own access prompt, not answered / denied. Allow it (Always
  Allow) and give Parallels Desktop Full Disk Access.

20 Nov 2026, 20:50 - dark mode everywhere, XPSBios 1.1, the 20:15 log (src zd)
  Dark mode (owner, screenshot 8.31.06 pm: black title on the dark window,
  mid-grey cards with nearly invisible labels): the pane, the menu bar app's menu rows and Install XPS EFI now take
  AppKit's label colours (label / secondary / tertiary) instead of fixed greys, so text follows Light / Dark and the
  contrast settings by itself. The pane's cards are white 50 % in Light and a faint light fill in Dark (as System
  Settings' grouped boxes), re-coloured when the appearance changes while the pane is open; the history graphs use
  the text background / grid / separator colours; the line-art icons are template images with the secondary label
  tint. The menu bar image and the on-screen display were already appearance-aware and are unchanged.
  XPSBios 1.1: first run on the 9550 (New logs/dumps) worked; Package C State limit read "value not allowed" because
  0x111 carries four questions (one per CPU family) and 1.0 took the first (C7s at most) - now the one that allows
  C10; the 11 unnamed offsets got the firmware's names (SpeedStep, VT-x, the wake / DeepSx / SLP_LAN options, Wake
  on AC, Wake from Thunderbolt, Wake from S5, Wake on USB-C docks). Checked in QEMU against the owner's own forms
  and Setup bytes: 28 of 28 ok.
  20:15 log (XPSSMC 1.4.0, stage 4, nothing plugged at boot): force power on -> _E42 -> "TBT SW SMI" -> the helper's
  scan found the Ridge, NHI and Type-C xHCI with config space answering, but the xHCI driver hit "hardware exception"
  at start and REG_FW_STS read ffffffff: MMIO dead behind the bridges right after Dell's SMI - the same SMI pattern.
  1.4.2 (SMI off, bus tables now also with each listed device's BAR0 and command) is the next test.

20 Nov 2026, 21:20 - fresh pass (20:15 + 20:40 logs): XPSSMC 1.4.3, SSDT-TFGF / TBDBG 1.4.2, XPSBios 1.2, apps 2.8.1 (src ze)
  1.4.2 worked (20:40 log): "SOHP 1 -> 0", no "TBT SW SMI" any more, the Ridge appeared after force power on.
  Thunderbolt - why the NHI / Type-C xHCI did not answer when the Ridge came up after boot (20:15, 20:40): RP15's
  memory window was OFF in the hardware ("mem off": base above limit) although IOPCIFamily's "ranges" on RP15 say
  c4000000 + 0x18100000 (prefetchable 0x2011100000 + 0xfeef00000, I/O 0x2000 + 0xd000), and the Ridge's own bridges
  had their windows (c4000000-dc0fffff, DSB0 c4000000-c40fffff, DSB2 c4100000-c41fffff). Config cycles passed (bus
  numbers), memory cycles did not: REG_FW_STS ffffffff, "AppleUSBXHCI::start: hardware exception". With the adapter in
  from power on (19:34) the firmware had set the window at POST, so the NHI answered then. 1.4.3 writes RP15's windows
  as IOPCIFamily assigned them whenever the hardware differs (stages 2+: every second, before force power on, and in
  XPSTBProbe when the NHI does not answer, which then reads the ICM again). Logged "RP15 windows (...) set as
  IOPCIFamily assigned them"; property tb-windows.
  ACPI: Dell's _E42 calls itself after "OS up" (DPTF); the second run creates OperationRegion SPRT again and ACPICA
  stops both (AE_ALREADY_EXISTS, 20:15 / 20:40: the first plug event after force power on was lost). SSDT-TFGF's
  \_GPE.XE42 is the same second pass with its own region; the config patch "_E42 re-run to XE42" (DSDT bytes
  LEqual DPTF One _E42, once) points the call there (follows SSDT-TFGF, every boot). acpiexec with the real DSDT: the
  stock DSDT fails with AE_ALREADY_EXISTS, the patched one runs XE42 to its end. Dell's SSDT "IdeTable" (needs
  SAT1, never loads) is dropped (ACPI > Delete). The trace ring is 128 (it lost 26 messages of one storm).
  CPU / battery: CPUFriendDataProvider has EPP 0x00 (maximum performance) in all five vectors. Install XPS EFI > Power
  > CPU: keep / maximum performance 0x00 / balanced 0x80 (Linux's default) / battery saver 0xC0 - the build makes
  these from the EFI's own Info.plist with only the "epp" value changed (tools/cpu-epp.py), the installer only copies
  over a CPUFriendDataProvider it knows. XPSSMC reads HWP (cpu-hwp, cpu-epp); the pane shows it (Power > CPU
  preference). The iGPU config (KBL 0x59160000 on the HD 530, rps-control, DVMT 128 MB / MAX, RC6) has nothing left
  to gain safely; a lower CPU EPP leaves it more of the package power.
  Sleep / hibernation (owner): Install XPS EFI > Power
  > "Hibernate below 20 % on battery" (on by default) sets pmset - battery: hibernatemode 3, standby 1,
  highstandbythreshold 20, standbydelaylow 300, standbydelayhigh 2592000; adapter: hibernatemode 3, standby 0. Every
  sleep keeps the safe-sleep image; hibernation (power off) only on battery below 20 %, 5 minutes after sleep. The pane
  shows it (Power > Hibernation). XPSSMC logs each wake's type from IOPMrootDomain (last-wake-type); Collect Logs adds
  pmset -g custom, the sleepimage and the hibernate / standby lines.
  BIOS tools: XPSBios 1.2 - Topics (CPU and power, graphics, sleep and wake, Thunderbolt and USB-C, PCIe / VT), a
  CPU screen (MSRs 0xE2, 0x1A0, 0x3A, 0x1A2, 0xCE, power limits 0x610, HWP), Export adds all NVRAM, both CMOS banks and
  the CPU registers. One picker entry (XPS BIOS); ControlMsrE2, modGRUBShell, RtcRw and Dump Firmware are switched off
  with the older ones.
  Other things in the logs, nothing to do: AppleSmartBatteryManager "SMC Key not supported" (VirtualSMC), IOVersatile
  can't load (an Apple kext without libraries for this Mac), APFS purgeable-record lines, Caffeine re-making its
  sleep assertion every 8 s (pmset flips MinutesToSleep 15 <-> 0 all the time), stale APFS preboot entries in the
  OpenCore log, a 1.2 MB opencode session file (dell-xps-15-9550-opencore-sleep-hibernation.json) and .bak kext
  folders inside the source EFI's Kexts folder (OpenCore ignores them).

20 Nov 2026, 21:50 - the 21:30 log: XPSSMC 1.4.4, apps 2.8.2 (src zf)
  1.4.3 worked: RP15's windows were right from the start, XE42 ran clean after "OS up" (no AE_ALREADY_EXISTS), SOHP
  stayed 0 across the wake.
  Thunderbolt after wake - why the Ridge came back dead: S3 takes force power, and with nothing plugged in the Ridge
  stays off. IOPCIFamily powered the Ridge's upstream bridge (PXSX, 6:0.0) on at 283.46 s, read ffffffff for 2 s,
  logged "PXSX: thunderbolt power on failed 0xffffffff", set IOPCIDeviceDeadOnRestore and skipped the restore (DSB0
  and the NHI followed: "pci restore no link"). XPSSMC turned force power on at 287.5 s, the link came up in 200 ms,
  but IOPCIFamily never restores a bridge it marked dead: buses 0/0-0, cmd 0000, nothing behind it, and a port reset
  by hand did not help. 1.4.4 (stages 2+): XPSSMC watches the upstream bridge's power as an interested driver; its
  power-on at wake waits (thread call, up to 2.5 s) until XPSSMC has set SOHP 0, turned force power on and seen
  RP15's link and the Ridge's vendor ID (read through RP15, not the bridge's shadow copy). Then IOPCIFamily restores
  the Ridge as it saved it. Logged "Thunderbolt at wake: ..."; property tb-wake-ridge; the pane's Thunderbolt card
  tooltip shows it. If macOS marks the Ridge dead anyway it says so (a restart brings it back). -xpssmc-notbwake: off.
  Force power stays on after wake (as stage 4 had it 2 s later).
  Stage 4 ICM: after the CIO reset REG_FW_STS read 000001a3 - NVM_AUTH_DONE (the firmware's own "up" flag; Linux
  waits for it after starting the ICM, and reads it instead of bit 0 on controllers where bit 0 is always set) and
  ICM_EN_CPU clear, ICM_EN_INVERT set. Bit 0 is the enable bit XPSSMC's own read-modify-write put back, not a status.
  1.4.4 counts that as halted, so XPSTBProbe lets Apple's Thunderbolt driver start (first time on this machine). It
  panicked once with a RUNNING ICM (before 1.4.1); if it panics now, boot with -xpssmc-icmstrict (Apple's driver kept
  off, as 1.4.3) or -xpssmc-notbnative, or install stage 3.

20 Nov 2026, 22:00 - installer 2.8.2: dark mode in the details well (src zg)
  The details lines were appended as attributed strings with no attributes, so AppKit drew them in black Helvetica 12
  whatever the appearance (black on the dark well in Dark, and not the well's fixed-pitch font). Each line now carries
  the fixed-pitch 10.5 font and AppKit's textColor, the well draws textBackgroundColor, clearing keeps the attributes.
  Step marks use AppKit's system grey / blue / green / red (lighter shades in Dark).

20 Nov 2026, 22:30 - the 22:02 log: XPSSMC 1.4.5, Collect Logs / installer script 2.8.2 (src zh)
  1.4.4 worked: the ICM read "halted" after the CIO reset and Apple's Thunderbolt stack came up for the first time -
  AppleThunderboltHAL / NHIType3, IOThunderboltController, the root switch (IOThunderboltSwitchType3) with its lane,
  PCIe and DP ports, AppleHPM on the IECS nub, the local node, Thunderbolt IP (en2). System Information shows the
  Thunderbolt bus (Dell, 40 Gb/s, firmware 26.0, "No device connected"). Apple's runtime power saving is off ("runtime
  power conservation disabled" - no Mac GPIO methods, as on osy86's NUC).
  Panic, the boot before (193 s, no sleep completed): "A kext releasing a(n) AppleThunderboltNHISpeedTestService ...
  has corrupted the registry" in AppleThunderboltNHISpeedTestPort::finalize, from IOService's terminate thread - the
  local node it sits on went away (most likely the sleep test, or a force power off / port reset from the pane) and
  Apple's diagnostic speed-test service over-released itself. 1.4.5:
  - XPSTBQuiet takes the speed-test service's match category (AppleThunderboltNHISpeedTestService) on
    IOThunderboltLocalNode with a higher probe score: Apple's never starts (nothing else uses it).
    -xpssmc-tbspeedtest: Apple's starts.
  - The ICM step does nothing when the controller is halted already (000001a3): Apple's driver powers the NHI off and
    on while it starts, and 1.4.4 ran the whole CIO reset again under it. After a power loss (S3, force power) the
    firmware is up again (NVM_AUTH_DONE) and the step runs as before.
  - Pane test commands force power off / port reset / rescan are refused while Apple's Thunderbolt driver runs the
    controller (they pull the Ridge from under it). -xpssmc-tbforce allows them.
  Collect Logs: kernel-before.txt (the kernel's Thunderbolt / PCI / sleep / XPSSMC lines from the 40 minutes before
  this boot - the boot that panicked) and install-log.txt (the last Install XPS EFI run).
  Hibernation: the battery settings were still macOS's (highstandbythreshold 50, standbydelaylow 10800, standby 1 on
  the adapter). The installer now sets each value with its own pmset call, reads each back and names any it did not
  take (one refused value no longer stops the rest).
  The Apple TB3 (USB-C) to TB2 adapter on the port enumerated only as its USB billboard device (1.5 Mb/s) right after
  Apple's driver took over: Thunderbolt alternate mode was not entered. Next test: unplug and plug it again with
  Apple's driver running.

20 Nov 2026, 22:45 - the 22:25 log (first sleep / wake with Apple's driver): XPSSMC 1.4.6, Collect Logs / installer
script 2.8.3 (src zi)
  1.4.5: no panic. XPSTBQuiet kept the speed-test service off; Apple's stack came up again at boot; the lid sleep
  (Apple's lateSleep 401 ms) and the wake from HID worked as such.
  Thunderbolt after wake: the Ridge kept its bridges through S3 (RP15 link 3023, upstream answering - 1.4.4's step said
  "nothing done"), but force power read off, and the NHI - which Dell's firmware shows only with force power on - did
  not answer when IOPCIFamily restored the Ridge's tunnel devices (that happens as soon as the Ridge's downstream
  bridges power on, not in the NHI's own power change): "waited for device NHI0 for 2001 ms (result: fail)", "NHI0:
  thunderbolt power on failed", IOPCIDeviceDeadOnRestore. Force power came 6 s later (stage 4 tick): the NHI answered
  with BAR0 0 / cmd 0, never restored; System Information: port "Link Status 0xe00002eb", 10 Gb/s. Wake also waited
  2.1 s in IGPU / HDAS / DSB0 (IOPCIFamily holds graphics and audio until the tunnels are restored) and 2.5 s in
  IOThunderboltController. 1.4.6, stage 4: the upstream bridge's power-on at wake now also turns force power on when it
  reads off and waits (up to 2.5 s) for the NHI behind DSB0 - read through the Ridge's own bus numbers, still set -
  before macOS restores any of it. The status line says when macOS marked the NHI dead. The wake line falls back to
  IOPMrootDomain's "Wake Type" (its "Wake Reason" is empty here).
  The Apple TB3 to TB2 adapter: AppleUSBHostBillboardDevice "UsbBillboardAltModeFailed" = Yes (supported / preferred
  mode Thunderbolt) - at boot before the ICM step (17.3 s, ICM still running), after wake, and after the replug at
  22:25:22. Thunderbolt alternate mode is not entered with Dell's ICM either, so this is the PD controller / adapter
  side, not Apple's driver. Open item.
  Hibernation settings: still macOS's after the 22:17 install, and its log went with the restart (/tmp). The install
  script now writes the options it got at the top of its log and keeps a copy in /Library/Logs/XPSSMC; Collect Logs
  takes it from there. Collect Logs: kernel-before.txt read the boot time wrongly (usec - 1970); fixed. New
  cpu-load.txt (top): the load average was 183 seven minutes after boot.

20 Nov 2026, 22:50 - pane header picture per model (apps 2.8.3, src zj)
  Owner
  .
  XPSIcon/Dell-XPS-15-9550.jpg cut out to a transparent picture as macOS shows a Mac (white background and the photo's
  floor shadow removed, edges matted against white, a faint contact shadow under the base), the bezel wordmark painted
  out (no maker logos in these tools), 512 x 512: pane/Model-102806e4.png. The pane picks Resources/Model-<host bridge
  subsystem, 8 hex digits>.png for the machine it runs on (this XPS 15 9550: 1028:06e4, read from its own PCI ids), else
  the XPSSMC laptop icon (Laptop.icns), else the drawn laptop. A picture for another model is one more PNG named
  after its host bridge subsystem.

20 Nov 2026, 23:10 - the 22:48 log, and Parallels in the installer: XPSSMC 1.4.7, installer 2.8.3 (src zk)
  Sleep / wake with Apple's Thunderbolt driver now works: at wake XPSSMC 1.4.6 found force power off (the Ridge's bus
  numbers reset this time), turned it on at the upstream bridge's power-on, IOPCIFamily restored the NHI (no "power on
  failed"), the ICM step halted the restarted ICM and Apple's driver re-plugged its root switch and DP adapters;
  System Information: port "Link Status 0x7", up to 40 Gb/s, as at boot. Wake cost: IGPU / HDAS 1.1 s (IOPCIFamily
  holds them until the tunnels are restored; the NHI needs about 1 s after force power), Apple's earlyWake 1 s.
  1.4.7: the ICM step stops waiting once the controller has read halted for 500 ms (2 s before, at boot and every wake).
  Hibernation: applied and verified this time (battery highstandbythreshold 20, standbydelaylow 300, standbydelayhigh
  2592000; adapter standby 0) - the install log (now kept in /Library/Logs/XPSSMC) shows each value.
  Load average 109 at 5 minutes: contactsd 187 %, WindowServer, Spotlight, Siri - macOS's own after-login work, not
  a driver.
  Parallels (owner):
  Install XPS EFI > Parallels (only when Parallels Desktop is installed) runs tools/setup-parallels.command with the
  extras. The Parallels logs had it trying to pass the laptop's own Bluetooth controller (14300000) and webcam
  (14600000) through to the VM again and again ("Failed to initialize the USB passthrough instance ... VZErrorDomain
  -6") and a USB connect timing out (PRL_ERR_TIMEOUT). The step:
  - new external USB devices: Parallels asks (prlsrvctl set --external-dev-auto-connect ask; XPSSMC_PRL_AUTOCONNECT
    guest / host for the other choices)
  - the laptop's own USB devices (ports the USB map marks internal, UsbConnector 255) stay with macOS: no VM
    assignment, autoconnect host - Windows gets the camera through camera sharing
  - every VM that is shut down: camera sharing, Bluetooth sharing, USB 3.0 (prlctl set); a running VM is named
  - macOS privacy for Parallels Desktop: Camera, Microphone, Bluetooth (Parallels KB 122203), Full Disk Access - read
    back where macOS allows, System Settings opened at the first one missing. macOS lets only the user turn these on
    (no installer can); quit and reopen Parallels Desktop afterwards.
  Parallels' command line comes with Parallels Desktop Pro / Business / Enterprise; on the standard edition the step
  says so and lists the same settings to set by hand. Collect Logs adds Parallels' own view (prlsrvctl info, usb list,
  VMs) and the privacy rows the Terminal can read.

20 Nov 2026, 23:25 - pane buttons on every macOS, the TB3-to-TB2 adapter explained (apps 2.8.4, src zl)
  System Report / Software Update:
   System Report only looked in /Applications/Utilities - since 10.15 System
  Information is in /System/Applications/Utilities, so on macOS 15 / 26 it did nothing. It now opens the app by its
  bundle id (com.apple.SystemProfiler: System Profiler to 10.6, System Information from 10.7), then by its path on
  each generation, as a URL (NSWorkspace openURL:). Software Update opened System Settings' first page; it now goes
  where this Mac's macOS keeps it: 13 - 26 System Settings > General > Software Update
  (x-apple.systempreferences:com.apple.Software-Update-Settings.extension), 10.14 - 12 System Preferences > Software
  Update, 10.8 - 10.13 the App Store's Updates, 10.5 - 10.7 the Software Update app.
  Thunderbolt, the Apple TB3 (USB-C) to TB2 adapter: it came up as its USB billboard only ("UsbBillboardAltModeFailed")
  in every log - at 18:44 with Dell's ICM running too. Known: on the XPS 15 9550 Dell's USB-C firmware does not offer
  the adapter's legacy Thunderbolt mode (Dell community, Dec 2016: "only USB billboard device is appearing"; Dell's
  engineer on linux-usb, Sep 2018: "Some Dell XPS systems do not support that TBT2<->TBT3 adapter ... XPS 15 9550").
  Not fixable from macOS; Thunderbolt 3 devices and docks are not affected. The pane's Thunderbolt card now says it
  on the Type-C line when a device shows only its billboard.
  The Type-C xHCI at wake: "going to state 2 failed ... save state failed ... attempting recovery", then it worked
  (the adapter re-enumerated): AppleUSBXHCI's own recovery after the Ridge's power came back.

20 Nov 2026, 23:45 - SD card at boot, Max Payload Size at the source, friendly pane tabs (XPSSMC 1.4.8,
RealtekCardReader 0.9.43, apps 2.8.5, src zm)
  Logs 20:15 and 22:48: a card already in the slot at boot never started (command transfer timeouts, CMD8 / ACMD41
  failing at 400 / 300 / 200 / 100 kHz). 20:15: Reset Reader at 348 s -> the card worked (6.7 MB read, 880 writes).
  22:48: one sleep -> the card worked after wake (disk7, 16 GB "OS X Base System", 112640 bytes read, 0 errors). Both
  power the card off; at boot nothing did: the driver's bus is "off" in software, so its first power-up skipped the
  power cycle and the card kept the firmware's state; between attempts it was off for 1-2 ms.
  0.9.43: a card found at driver start is powered off for real for 500 ms first; power-up follows Linux's
  sd_power_on (100 ms off, power, 1 ms, outputs, 74 free-running clocks; up -> on no longer repeats the whole
  power-on with 5 ms of partial power); after a failed transfer the command engine is stopped before CARD_STOP (Linux
  order; 0.9.42 timed out writing 0xfd54 every time). The card's state goes on the reader's nub ("xps-card",
  "xps-card-failures"). -rtsxxpsoff = 0.9.42 behaviour.
  XPSSMC 1.4.8: "xps-card" = failed for 2 s -> one reader reset (link disable + rescan, as Reset Reader); at most
  2 per boot / wake, never asleep or in the first 3 s after a wake; a reset in progress finishes before sleep.
  -xpssmc-nosdauto turns it off. Property sd-auto.
  Max Payload Size: IOPCIFamily's own log at 2.2 s, "payload set 0x2010 -> 0x2030 (at 3:0:0 10ec:525a)": it raises
  the reader to 256 bytes (RP02 can) but on x86 never writes RP02's DevCtl (0000 = 128). 0.9.42's fix never wrote:
  IOPCIDevice::findPCICapability() returns the capability's first register, not its offset, so it read offset 0x18
  of both and saw "128, ok" (FireWolf's IOPCIeDevice.hpp helpers have the same mistake - LTR read, CLKREQ write - left
  as they are). Only XPSSMC's watch fixed it, after the 30 s quiet time. Now:
    - the installer sets DeviceProperties pci-max-payload-size <00000000> on PciRoot(0x0)/Pci(0x1C,0x1) and its
      /Pci(0x0,0x0): IOPCIFamily (681.x macOS 15, 726.x macOS 26: bridgeMPSOverride / calculateTopologyMPS) keeps the
      domain at 128 at boot and every rescan (also after Reset Reader: RP02's own property stops the reset to 256),
    - 0.9.43 takes the offset from findPCICapability's second argument (start, card in, wake; "xps-mps"),
    - XPSSMC checks it from the first second.
  The SD power line shows the reader's PCI power state (D0-D3). Collect Logs: rtsx-dmesg.txt (the unified log had no
  RTSX line).
  Pane 2.8.5 (owner: Thunderbolt and SD tabs, testing text out, buttons and last command
  kept under Tools, state dots): full view - Thunderbolt: Thunderbolt, USB-C devices, Port chip, Port power; SD:
  Reader, Card, Card speed, Disk; "Last check" in a sentence. Debug view keeps every technical row, the test stage and
  the firmware trace. A dot at the top right of the Thunderbolt, SD card reader and Simple view's SD card headers with a
  word (Working / Partly working / USB only / Asleep / Not working; Ready / Card ready / Starting / Retrying / Card
  won't start / Not found): macOS's own NSStatusAvailable / PartiallyAvailable / Unavailable / None images, drawn by
  the running macOS (13, 14, 15, 26 alike).
  TB3-to-TB2 adapter (and so a Thunderbolt 1 / 2 dock such as Belkin's): still the 23:25 limit - not testable here.

20 Nov 2026, 23:55 - Power & Cooling tab the same way (apps 2.8.6, src zn)
  Dots on Cooling (Automatic / Quiet / Cool / Hot / Not readable), Battery (word = Charging / On battery / Charged /
  Not charging, colour = health: green 80 % and up, amber 60-79 %, red below), Display (Working / No brightness) and
  Power and sleep (Working / Hibernation off / Wake problem). Full view: Capacity (mAh) and Voltage / power only in the
  Debug view; Adapter "Connected"; Sleep "Woke fine 3 times"; Hibernation "Off (sleep only)"; Processor "Balanced
  power" (the EPP number stays in the Debug view); the fan line is a sentence (Automatic: the laptop sets the fans by
  itself, ...). Dots now sit on the header line section() really drew (it moves 4 pt down when it closes a card).

21 Nov 2026, 00:15 - deep pass of logs 23:41 (zl) and 23:52 (zm) (RealtekCardReader 0.9.44, src zo)
  SD card in the slot at boot (23:52, 0.9.43 / 1.4.8 / DeviceProperties): FIXED. No "payload set" line from
  IOPCIFamily any more, the reader came up at DevCtl 2010 (128 bytes) from the first scan ("xps-mps": "card at start:
  reader 128, root port 128 bytes - ok"); "card power off for 500 ms", "card ready at 400 kHz" at 3.3 s, first try;
  6.75 MB read, 320 KB written, 0 errors; no automatic reset needed; card taken out at 248 s ("removed").
  Thunderbolt at boot (both): Apple's driver up at 15 s, ICM halted after 450 ms (1.4.7; was 2000 ms), System
  Information "Up to 40 Gb/s"; a USB drive on the USB-C port worked (disk7). 23:16 (zl): the TB3-to-TB2 adapter
  again came up as its USB billboard only - the 23:25 limit, so the Thunderbolt 1 / 2 dock cannot work through it.
  Parallels: every pass-through of a USB drive to Windows failed - SanDisk, dynabook, Verbatim, Kingston, since
  11 Nov, on the A ports and the USB-C port alike - "Open host device" then at once "User have not autorized access
  to USB Device", err -591, no dialog. That is macOS's device-capture authorization (IOServiceAuthorize: the VM app's
  com.apple.vm.device-access entitlement, then IOServiceAuthorizeAgent's Allow / Always Allow / Deny), not the EFI.
  setup-parallels now turns on SmartMount (prlctl --smart-mount on: USB drives and SD cards show in Windows while
  macOS keeps them - Parallels' own advice for storage); Collect Logs saves parallels/usb-authorize.txt (the agent's
  log, prl_vm_app's entitlements, the agent's launchd state) for the next try.
  0.9.44: the block storage device carries the controller's Protocol Characteristics ("Secure Digital", "Internal")
  as Apple's SD readers do; Parallels logged "[IOSDBlockStorageDevice] Error creating ProtocolCharacteristics dict"
  at every disk scan without them.
  Seen, not changed: corespotlightd at 345 % right after boot (Spotlight indexing the new volumes - it settles);
  AirportItlwm's scan results logged ~10 times a second every boot (log noise; Wi-Fi works); Dell WMI events with an
  empty buffer (XPSSMC re-reads the keyboard light on those, as intended).

21 Nov 2026, 00:10 - an SD card icon (apps 2.8.7, src zp)
  The SD card reader's sections (SD Card tab, Simple view's SD card) had the gear; mon_draw.c draws an SD card now
  (MON_ICON_SDCARD: standing card, the corner cut at the top right, the write-protect notch, three contacts), the
  same flat template image as the other section icons, so it follows Light / Dark like them.

21 Nov 2026, 00:30 - log 00:15 (zp: RealtekCardReader 0.9.44, XPSSMC 1.4.8, apps 2.8.7) (src zq)
  SD card at boot: second boot in a row fine - power off 500 ms, ready at 400 kHz at 3.4 s; the card was formatted
  FAT32 ("NO NAME") and written: 3.6 MB read, 67.8 MB written, 0 errors. With 0.9.44's Protocol Characteristics the
  card is "(internal, physical)" in diskutil, as SD cards in a Mac's own slot are, still Ejectable / Removable; a card
  in the slot at boot now comes before the APFS container (disk1, container disk2).
  Thunderbolt at boot fine again (40 Gb/s, ICM 450 ms); USB-C drive plugged / unplugged twice, buses re-listed.
  Parallels: the SanDisk pass-through failed the same way ("User have not autorized", -591). The first
  usb-authorize.txt: prl_vm_app carries only com.apple.security.hypervisor (no com.apple.vm.device-access), so macOS
  lets it capture a device only as root (IOUSBLib: entitlement + IOServiceAuthorize, or root; Apple DTS: root from a
  daemon fails too). The SD card as Parallels' "Virtual Mass Storage" (VIRTUAL@MSC /dev/rdisk1): open() EBUSY - the
  volume was mounted (Spotlight was indexing it). SmartMount stays the way for drives and cards. Collect Logs now:
  the ioserviceauthorized / IOServiceAuthorizeAgent log without launchd's lines, prl_vm_app's entitlements, file mode
  and owner, the services' launchd state, each VM's sharing / USB settings (prlctl list -i: vm-settings.txt), the
  last setup-parallels run (install-xps-extras keeps it in /Library/Logs/XPSSMC/setup-parallels.log), and mount /
  rdisk / SmartMount lines from the VM log.
  corespotlightd at 345-423 % in the first minutes of the last two boots: macOS indexing (the new card and drives);
  it settles.

26 Nov 2026 - apps 2.8.8: Type C / HDMI video without a replug, graphics tests, carry-overs from AspireSMC (src zr)
  Type C video: the Thunderbolt chip sleeps while the USB-C port is empty; a video cable wakes it, and its picture is
  ready only after the graphics driver has already looked and found nothing - so it took a replug. The menu bar app
  now asks the driver to look at the outside connectors again (IOServiceRequestProbe, what Detect Displays did) 1.5,
  4 and 9 s after a device appears behind the USB-C port's root port (RP15) and after wake. The built-in screen is
  never probed. Detect Displays by hand: the menu bar app's menu, pane > Thunderbolt > Tools, or the Project key.
  Off switch: pane > Thunderbolt > "By itself after plugging in" (pref TypeCRedetect). No power assertion: nothing
  keeps the laptop awake.
  Install XPS EFI: a Graphics pop-up first in Options - Recommended (render control off, which made the flicker
  rarer), then one-change tests: Type C / HDMI first plug (only the built-in screen forced on), Skylake tiling fix,
  backlight registers fix, full link rate for the 4K screen, no AGDC, all of them, all with render control back on,
  keep. One test per restart; Recommended takes a test back out. The window is wider than tall now and the details
  are in their own log window (Window > Show Log, Command-L), as in Install Acer EFI.
  Ready zip: rps-control 0; LaptopDump 1.5 in the picker as "Hardware dump (BIOS, ACPI, EC, PCI, audio)", hidden
  until Space is pressed; zips open in old OS X Archive Utility (a folder entry for every folder, no Zip64).
  Pane: Lights & Keys > Menu bar icon - D in a ring, cog, spanner, three dots, chevron or an x86 chip (pref MenuIcon).
  Menu bar app: once a minute, if the laptop has been idle past its sleep time and is still awake, the log says
  what holds it awake (read only).
  Collect Logs: graphics and screens (IGPU properties, framebuffers, kernel connector lines, the re-detect lines),
  and the newest LaptopDump runs from the EFI partition.

Extra Apps & Tools 1.2.28, Legacy Software Update 1.3.6.7 (xps-1224z, 30 Dec 2026)
  From the Acer project (build/extras-apps-32b-more, build/ui-7m-lsu21-xps, build/netfetch-2b), as the XPS and E6230 copies:
  the script without the 10.6 to 10.10 system patches. New for this laptop: what is installed is recognised and not loaded
  again, and what we use from Wowfunhappy (here mostly TextMate and NetNewsWire Lite) is followed on its maker's own pages: a
  newer version there is shown and installed without a new package from us. Such a newer file has no checksum pinned by
  us. What vouches for it: HTTPS with checked certificates to mavericksforever.com and github.com only, never a link to
  another site, and for GitHub files GitHub's own SHA-256; a file that fails is not installed and what is in stays.
  The package's VacuumTube is 2.1.3.16 (1080p and colour fixes are for 10.9 and 10.11; its web engines for 10.5 to 10.8
  are not in this package). Downloads use our curl with mbedTLS 3.6.8 (net/, build/netfetch-2b).
  Install XPS EFI 2.9.11: when a config has PlatformInfo's UpdateDataHub or UpdateSMBIOS off or missing (and Automatic
  on), the install switches it on and says so; without them no macOS starts. Nothing changes on a config that has them.
  build-xps.command: two more checks no longer use "grep -q" behind a pipe (under pipefail it could hide a hit).

XPSRC6Fix 1.0.0: the graphics chip's deep idle comes back after a sleep (xps-1230a, 30 Dec 2026)
  Fault (26 Dec): from one wake on, the graphics chip never reached its deep idle (RC6) again until a restart, about 5 W
  more for the whole session. Apple's driver switches RC6 off for good when register 0x8504 reads 0 at an idle moment;
  it reads 0 after Intel's known "RC6 context" fault, and also whenever the chip sleeps. XPSRC6Fix (ours, a Lilu plugin,
  thirdparty/rc6fix with its source; built in the cloud like XPSMusicFix) asks again with the chip held awake: a false
  alarm switches nothing off, and after a real one RC6 comes back at the next wake, as Linux does it. Until the alarm
  fires it only passes four calls of Apple's driver on. macOS 15 and 26 (MinKernel 24.0.0, MaxKernel 25.99.99).
  It is a test add-on (Install XPS EFI 2.9.12, Advanced, Test Add-ons, XPSSMC_RC6=on|off|keep) and has NOT run on this
  laptop yet. Like the two of 30 Dec, the first install on the laptop switches it on, once, and says so; the line
  "rc6default 1230" in efi-options.txt records that and Off then stays off. The rescue USB never has it. If the laptop
  does not start with it: rescue USB, then switch it off there; or the boot-arg -xrc6off for one start.
  What it did is in the property "xps-rc6fix" of the graphics device (IGPU) in ioreg, on Release installs too:
  "routed 4 of 4; alarms 0; starts and wakes N" means it is in and nothing happened. Collect Logs saves it with ioreg.

Collect Logs 1.0.44, Legacy Software Update 1.3.6.9, Extra Apps & Tools 1.2.29 (xps-1230d, 30 Dec 2026)
  Collect Logs (build/ui-7m-cl44-xps): All Logs also collects what is being watched now: graphics deep idle (the page
  xps-tracking.txt has XPSSMC's reading and the XPSRC6Fix driver's own count), sleeps, start times and the undervolt.
  Extra Apps (build/extras-apps-33a-more): the package's VacuumTube is 2.1.3.17. Its own copy of curl, used on 10.4 to
  10.8 only, has mbedTLS 3.6.8 like our other tools; on this laptop nothing looks different and macOS 10.9 and later are
  not offered the new build for that alone. Legacy Software Update (build/ui-7m-lsu23-xps) accepts the newer script, and
  extra content for GarageBand, Logic Pro, MainStage and Final Cut (loops, instruments, sounds) starts unticked in its
  list; the apps' own updates stay ticked.
  build-xps.command: a new check (apppins1) stops the build when Collect Logs or Legacy Software Update does not hold the
  checksum of the script it runs; such an app would refuse to work.

Legacy Software Update 1.3.6.10 (xps-1230e, 31 Dec 2026)
  From build/ui-7m-lsu24-xps, with update-old-macos.command 1.3.3 (build/lsu-sounds34): a plain run of the script, which
  is what "Run in Terminal…" starts, now also leaves out loops, instruments, sounds and other extra content for
  GarageBand, Logic Pro, MainStage and Final Cut, and says so. They install when they are ticked in the list, or with
  --install. The app holds the new script's checksum; the older app and the newer script (or the other way round) do
  not go together, and the build's apppins1 check stops on such a pair.
  build-xps.command (xps-1230f): a new check (copies1) reads the finished package and stops the build when any copy of
  update-old-macos.command, install-extra-apps.command, extra-apps-catalog.txt or collect-xps-logs.command in it, in
  whatever folder, is not this tree's file, or when one of the four is in no folder at all.

Install XPS EFI 2.9.13: Extra Apps & Tools (xps-1230h, 31 Dec 2026; the pane thread's round xps-xapps1)
  The pane's "Extra Apps & Tools…" button only opened Install XPS EFI, as its other button does: the pane left its
  request (OpenExtraApps in org.xpssmc.installer) and the installer never had the list. It has it now
  (tools/installer/xps_extraapps.inc, from Install Acer EFI's sheet). The pane's button goes straight to the list, also
  when the installer is open already; a request older than two minutes is dropped, and during an install it waits.
  The installer's window has a button "Extra Apps & Tools…" of its own beside Advanced. One switch per item in the
  script's groups; what is installed already starts off; "Install on" shows only when more than one macOS is found. One
  password, a result per item, Show Log. It runs the package's extras/install-extra-apps.command (--list as the user,
  --install as administrator), the script Legacy Software Update runs too. The pane itself is not changed.

IOAudioHDA "2.0.1 XPS 1" and headset helper 1.9 (xps-1230i, 31 Dec 2026; the sound thread's round xps-iohda1)
  Owner, 30 Dec The stock IOAudioHDA 2.0.1 has no way for a program to send the sound
  chip a command, so with that test add-on on, the headset helper could do nothing. thirdparty/addons/IOAudioHDA.kext
  is now our build of 2.0.1 (complete source beside it: IOAudioHDA-2.0.1-XPS1-source.tgz, GPL-3.0; built in the cloud,
  the Mac compiles nothing). On this laptop's sound chip only (ALC298 10ec0298, subsystem 102806e4): the headset
  microphone (pin 0x18) is the second source of the built-in input and follows the headphone plug, and a client that
  only root can open (type 'JACK', property IOAudioHDAJackClient on IOAudioHDAController) passes on the few commands
  the helper needs: a fixed list, nothing while the chip sleeps. On every other board the driver is as released.
  tools/combojack/xps-combojack.c 1.9: when AppleALC's client is not there it uses that one. With AppleALC it sends
  exactly the commands 1.8 sent. combojack.state gains a last line driver=alc|iohda|none.
  Still a test add-on, off unless picked. Where it is on already, the next install puts this build in its place and
  says so in the summary. Ways out: its box under Advanced, Test Add-ons; -iahdanojack (driver as released, for one
  start); -iahdaoff (driver off for one start); the rescue USB starts without add-ons. Install XPS EFI 2.9.14.

Legacy Software Update 1.3.6.12 (31 Dec 2026; build/ui-7m-lsu32-xps)
  Knows the new shared machine-kind.sh. Nothing else changes.

Legacy Software Update 1.3.6.11 and the Extra Apps script of extras-apps-37a (31 Dec 2026; build/ui-7m-lsu31-xps)
  VacuumTube is left out only when the disk really has no room for it. The app holds the new script's checksum.

Collect Logs 1.0.54 (31 Dec 2026; build/ui-7m-cl54-xps, script of payload-cp45c)
  The logs cover every Apple feature (AirDrop, Handoff, AirPlay, Sidecar, Universal Control, Continuity), stalled
  AirDrop tries and the Wi-Fi driver's values. The app holds the new script's checksum.

Collect Logs 1.0.53 (31 Dec 2026; build/ui-7m-cl53-xps, script of payload-cp44a)
  The laptop's place on the map no longer comes along in the logs. New are the touch log, the start timeline and a note
  when the power source changes. Idle sleep is held off only while a performance test runs. The app holds the new
  script's checksum; tools/collect-xps-logs.command is the same file.

Collect Logs 1.0.48 (31 Dec 2026; build/ui-7m-cl48-xps, script of payload-cp35a)
  Names of iCloud folders and odd forms of pairing codes no longer come along in the logs. The performance test starts the
  part with pictures after 20 s and says what to do meanwhile. The app holds the new script's checksum;
  tools/collect-xps-logs.command is the same file.

Collect Logs 1.0.47 (xps-n37h, 31 Dec 2026; build/ui-7m-cl47-xps, script of payload-cp34b)
  Reads the BIOS lock driver's result and XPSSMC's "cpu-limits" after each phase of the performance test. continuity.txt has
  the Wi-Fi driver's values again (macOS's grep refused the search), each different log line once with its count, and the
  connections of eight Apple programs without addresses. Searches start with 5 minutes and get 240 s on battery. One hint
  names all files that are not complete. displays/frames.txt counts by start-up and has the 3 minutes before the run.
  The app holds the new script's checksum; tools/collect-xps-logs.command is the same file.

Collect Logs 1.0.46 (xps-n36c, 31 Dec 2026; build/ui-7m-cl46-xps, script of payload-cp33a)
  One search of macOS's log in slices, newest first, instead of three that ran out of time on a busy laptop. Low Power
  Mode is named beside the speed results. Programs that keep a core busy are listed. New: displays/frames.txt (late screen
  frames from macOS's own records) and continuity.txt (Universal Control, Sidecar, Handoff, Watch unlock; known words
  only, no names). The full performance test sets machdep.xcpm.epp_override for 40 seconds and puts the old value back,
  also after a Stop. The app holds the new script's checksum; tools/collect-xps-logs.command is the same file.

Collect Logs 1.0.45 (xps-1230j, 31 Dec 2026; build/ui-7m-cl45-xps, script of payload-cp31a)
  Corrections from the first real run on the laptop (bundle of 31 Dec): the add-on lines of Install XPS EFI are read
  with their tabs (they showed "not picked"); the battery's own percentage and macOS's are read at the same moment;
  IOAudioHDA's speakers and microphone count; the Wi-Fi hint counts "link down" only; the performance test says "not
  tested" instead of FAILS when the laptop was busy before it, and takes the graphics chip's speed from XPSSMC 1.4.25
  (command gfx-load, sent as the logged-in user while the test's graphics part runs; an older XPSSMC refuses and the
  test goes on as before). The app holds the new script's checksum; tools/collect-xps-logs.command is the same file.

IntelBTUnified: a warning (xps-1230k, 31 Dec 2026; Install XPS EFI 2.9.15)
  Both bundles of 31 Dec, with this test add-on on: bluetoothd restarts every 11 to 25 s once headphones are connected
  (IOAudioHDA was on too, so which of the two is not proven). Proven by the Bluetooth thread: on the AX200 the add-on has
  the same bluetoothd patches and firmware file as BlueToolFixup 2.7.3 with IntelBluetoothFirmware_254, so it adds
  nothing, and it keeps the chip at full USB power, which cancels our Bluetooth power saving. The box under Test
  Add-ons says so now, and every install with it on says so in its summary. Nothing is switched by itself.

XPSRC6Fix 1.0.0 is proven on the laptop (xps-1230m, 31 Dec 2026; Install XPS EFI 2.9.16)
  Bundle of 31 Dec 07:44 (start 07:41, no sleep): Apple's driver raised its alarm once, 1576 s after the start. The
  driver found GT, render and media asleep (0000), woke the chip in 120 us, read the context register as 0fc004c3,
  called it a false alarm and switched nothing off; RC6 was 74.9 % at the end of the run. Without it Apple's flag
  would have been cleared and the next wake would have written RC6 off until a restart (the fault of 26 Dec). An
  earlier bundle shows RC6 back after a lid sleep with it in. The row under Test Add-ons and the install summary say
  "proven" now. Nothing is switched: it stays on by default with its Off switch, and the rescue USB never has it.

IntelBTUnified: the warning corrected (xps-1230m, Bluetooth thread, 31 Dec 2026)
  The xps-1230k paragraph said the add-on has the same firmware as the usual drivers. It does not:
  IntelBTUnified 1.3.3 carries AX200 firmware of December 2019 (build 111), IntelBluetoothFirmware_254 loads August
  2024 (build 193). All three broken bundles of 31 Dec ran with the add-on (chip version v256); the working one, after
  a power-off without it, shows v8641 (low byte 193). Old firmware staying in the chip is the likely cause of the
  AirPods failures, not proven. The box, the summary line while it is on and the line when it is switched off now
  say: older firmware, and a full shut-down with the charger out after switching it off (a restart is not enough).

What the logs show working becomes a default, IntelBTUnified goes (xps-1230n, 31 Dec 2026; Install XPS EFI 2.9.18)
  Owner, 31 Dec
  . From the picks of the bundles of 31 Dec 14:31 and 15:10:
  - IntelBTWakeFix: comes on once (mark "btwdefault 1231" in efi-options.txt) on macOS 26 with the AirDrop driver.
    Bluetooth came back after both sleeps logged with it; it is not faster than our own restart. Off stays off.
  - EXTRAS.tsv: link power saving for the Wi-Fi card and the card reader (L1, "may save battery", not measured) and
    faster AirDrop discovery are default-on rows now. These defaults are picked once per laptop, so a laptop that
    has had its defaults keeps what it has.
    The shipped config gets the row's other half (-rtsxl1, pci-aspm-default) from xps-cont2b's xps_wifi_fold.py.
  - IntelBTUnified (owner's card of 31 Dec): in all four bundles with it on,
    bluetoothd kept restarting on the add-on's firmware of 2019. Its row and the AirPods row under it are gone from
    Test Add-ons; an install switches it off where it is on, brings the usual Bluetooth drivers back and asks for
    one full shut-down with the charger out. XPSSMC_BTU=on switches nothing on. The kext stays in the package.
  - The newer AirDrop driver (row newdrv) is proven (Universal Control, bundle of 31 Dec 15:10): the rule that put
    the Wi-Fi test options back to off once per laptop (mark "wxtest 1224") now covers awdlfree alone, in the script
    and in the app. That lets xps-cont2 make newdrv a default row.
  Already defaults before: XPSRC6Fix, the real battery percentage, IntelSpeedShiftEPP (its battery value does not
  hold yet), the AirDrop driver with 802.11ax. Not defaulted: rows the logs do not prove (awdlfree, IOAudioHDA, the
  Apple Watch row). Smoother window animations as a default: xps-1230o.

One finger scrolls open menus (xps-1231a with the touch round tch19, 31 Dec 2026; XPSSMC Monitor 2.9.14)
  Owner, 31 Dec
  . On the touchscreen a drag over an open menu (pop-up and drop-down lists, menu bar menus) now scrolls it, up
  and down only; before, the drag was a press and its lift picked whatever lay under the finger. A tap picks.
  Resting a quarter of a second and then sliding picks as before; a slider inside a menu is still dragged.
  A tap that lands 1 to 4 pt beside a control is moved onto it also where the app names nothing for the exact spot
  (1 touch in 10 in the logs of 25 to 27 Dec), unless the app took over 30 ms to answer; never onto a close button.
  Off: defaults write org.xpssmc.monitor TouchMenuScroll -int 0 (the tap part goes off with TouchSnap, as before).
  No timer, nothing at sleep or wake, no driver access. Not proven on the laptop yet: that macOS's menus take our
  scroll events as they take the trackpad's.

Notifications, edge swipes and turning photos by touch (xps-1231d with the touch round tch20, 31 Dec 2026; XPSSMC
Monitor 2.9.15)
  Owner, 31 Dec
  
  ; turning did nothing in Photos (it works in Maps).
  On the touchscreen: a swipe to the right on a notification closes it (a stack: all of it); resting a finger on one
  shows its buttons instead of right-clicking, and a tap beside such a button presses it. A swipe in from the right
  edge opens Notification Center, down from the top right corner Control Center, down from the middle of the top
  edge Spotlight (with a hidden menu bar that swipe shows the menu bar, as before). In Photos, two fingers turned
  by about 35 degrees rotate the photo a quarter turn when they lift, twice from 135 degrees; Photos has no turning
  gesture of its own. The swipe for a hidden Dock or menu bar starts within 24 pt of the edge instead of 14, may
  slant, a short flick is enough, and a slow app no longer loses it.
  Each can be switched off: defaults write org.xpssmc.monitor <name> -int 0, with TouchNotifications,
  TouchEdgeRight, TouchEdgeCorner, TouchEdgeTop, TouchPhotosRotate (the Dock and menu bar swipe: TouchEdges, as
  before). No timer, nothing at sleep or wake, no driver access, touchscreen only.
  Not proven on the laptop yet: the name of the notification's close action (where macOS refuses it, the swipe a
  trackpad would make is sent), the menu bar's clock and Control Center items being found, and Fn-N / Fn-C as keys.

The large window buttons by touch, and the Split View divider (xps-1231e with the touch round tch21, 31 Dec 2026;
XPSSMC Monitor 2.9.16)
  Owner, 31 Dec, with a screenshot
  
  .
  The row of large window buttons now lies on a solid panel, light or dark as the system, no longer on glass: the
  glass bent the real buttons under it into its rim and let the real green one shine through. In full screen, and
  where the green button is greyed out, the row is three buttons wide, and in full screen its green button shows a
  leave-full-screen sign (two corners pointing at each other) instead of a plus. A tap to the right of the row goes
  to the window.
  Split View: a sideways drag that starts within 24 pt of the divider between two full-screen windows takes hold of
  the divider. Taps, scrolling up and down and sliders there stay as they are.
  Off: defaults write org.xpssmc.monitor TouchSplitView -int 0. No timer, nothing at sleep or wake, no driver
  access, touchscreen only. Not proven on the laptop yet: that macOS gives the divider our press 5 pt outside the
  window's edge.

The on-screen display on macOS 26: Light / Dark and the round ends (xps-1231f, 31 Dec 2026; XPSSMC Monitor 2.9.17)
  Owner, 31 Dec; "tahoe osd has it's look, macos
  versions prior have theirs. remember that". So this is macOS 26 only; macOS 10.13 to 15 keep their own panels
  untouched.
  Our panel (Wi-Fi, Bluetooth, power source, keyboard light, keys) is a capsule of glass at the top right. Three
  faults, read from the code and from how the system's own display is built, NOT seen on the laptop (there was no
  picture of it): (1) its window was exactly as large as the capsule, so the rim and shadow the glass draws
  outside its own frame were cut off straight, and a window shadow lay on top of that; (2) plain glass takes its
  brightness partly from what lies behind it, so a Dark panel could look light over a bright window; (3) the ink
  followed the appearance the glass gave its content, not the system's setting.
  Now: the capsule is 308 x 64 pt with fully round ends, 8 pt under the menu bar and 8 pt from the edge - the
  measures of the system's own volume display - inside a window 16 pt larger on every side, without a window
  shadow. Ink is white in Dark and near black in Light, from the system's setting alone, and the glass is tinted
  towards the same (dark grey or white).
  Strength of the tint: defaults write org.xpssmc.monitor OsdTint -int 0..100 (50; 0 = plain glass as before).
  Nothing runs while the panel is hidden; no timer added. Not seen on the laptop yet: how strong the tint looks.

Dragging rows and handles by touch, and gestures in the touch log (xps-1231g with the touch round tch22, 31 Dec 2026;
XPSSMC Monitor 2.9.18)
  From the first touch log with the new gestures (31 Dec, 8:42 PM): three tries to drag a reading in the pane and one
  in a list ended in the right-click menu, because the driver's press-and-hold click came after half a second.
  A finger that rests on a row, a list, a handle or an unnamed spot and then moves now drags it, as icons have
  done for a while. Held still there, the menu opens after 0.9 s (TouchIconHold) instead of 0.5 s. Text, buttons,
  web pages, text areas and menu bar items keep the 0.5 s menu.
  The pane's readings rows (pane 2.13.64) call themselves handles: their right 36 pt drag at once, the rest of the
  row scrolls the list. Pane 2.13.64 and this belong in the same update: with the pane alone a one-finger drag
  anywhere on a row would move the row instead of scrolling.
  touch.log names our gestures on the touch's line: go=dock, menubar, notifications, controls, spotlight, close,
  photos or divider, and went=asked, done or other. No app names, no contents; Troubleshoot only, as before.
  No new preference, timer or driver access. Back to the old timing: TouchIconHold 500 in the pane.
  Not proven on the laptop yet: that macOS reports the pane's row as the handle under the finger.

Troubleshooting starts fast again: the start-up text is its own box (xps-1231h, 31 Dec 2026; Install XPS EFI 2.9.22)
  Owner, 31 Dec.
  The first Troubleshooting start (8:42 PM bundle) took 151 s until the screen was ready; the Release start of
  5:06 PM took 15. Every step was late from the kernel's first seconds (start-up disk found after 27.3 s instead
  of 2.3, graphics driver after 100.9 instead of 12.5), before any program ran: with -v each line of the detailed
  logging is drawn on the 4K panel before the kernel goes on. Likely, NOT proven: the first Troubleshooting start
  without -v proves it (start-timeline.txt in the next bundle).
  Troubleshooting now leaves -v out. Everything else it switches on stays: debug=0x100, -dbgenhiolog, -dbgenhdbg,
  -liludbgall, msgbuf, DebugEnhancer, the debug builds, OpenCore's log file. The lines reach the logs without -v.
  The text is one box: Install XPS EFI, Advanced, Troubleshooting, "Startup text" (off by default; for a start that
  hangs). Script: XPSSMC_BOOTTEXT=1. Installing Troubleshooting again without the box takes -v out of a laptop
  that has it.

XPSTBWake 1.0.1: the first version never reached Apple's driver (xps-1231i, 31 Dec 2026; Install XPS EFI 2.9.23)
  XPSTBWake 1.0.0 ran on the laptop on 31 Dec with its box on and did nothing: two wakes still waited Apple's full
  second for Thunderbolt (1015 and 1010 ms) and it left no "xps-tbwake" property. Cause, read in Lilu's source: a
  driver that is loaded before Lilu begins to listen is reported to a plugin only if the plugin asks for that, and
  1.0.0 did not. IOThunderboltFamily is in the boot collection and its chip is found early. 1.0.1 asks, as NVMeFix
  does for the SSD driver. Likely, not proven: 1.0.0 left no trace of where it stopped.
  So 1.0.1 also always says what it did: property "xps-tbwake-hook" on its own node XPSTBWake in ioreg, "on" or
  "off: ..." with the reason, at the latest after the first sleep. What decides the wait is the same code as before.
  1.0.1 is therefore the first version that changes anything at a wake, and it has not run on the laptop: it still
  ships off (Install XPS EFI, Advanced, Test Add-ons, "Screen back sooner after sleep"). A laptop that has the box on
  gets the new files and keeps it on. To judge it: "xps-tbwake-hook", "xps-tbwake" on the Thunderbolt controller after
  a wake, "xpssmc-icm" still "halted", and the wake time in the logs. Off for one start: boot-arg -xtbwoff.

VacuumTube comes with the extras (xps-1231j, 31 Dec 2026)
  owner, 31 Dec
  . Until now VacuumTube was on the image and went into /Applications only through Install XPS EFI's
  Extra Apps sheet. Now the extras step (install-xps-extras.command, run by Install XPS EFI with every install) puts
  it in: it calls Extra Apps for this one app, from the copy in the package, without the network. A copy that is in
  and current stays; an open VacuumTube is left alone; a disk without room gives the line "VacuumTube was left out";
  any other fault is a failed step and is in the install log. On macOS 15 and 26 it is the one app with Safari's
  web engine, so there is no larger "full" copy to leave out. Not run on the laptop yet.

Touch in every iPad-style app (xps-1231k with the touch round tch23, 31 Dec 2026; XPSSMC Monitor 2.9.20)
  owner, 31 Dec: the one-finger fix for Home and Weather. Until now it knew ten
  Apple apps by name, and any other app only by a window group whose name was never checked on a Mac. Now the app
  under the finger is judged by its own program file: the first 48 KB say whether it was built for Mac Catalyst
  (the iPad side of macOS). The names and the window group stay as the fallback. Read once while the same app stays
  in use, on the touch queue, and only for a drag that no scroll area answers for. Apps that are not Catalyst but
  draw their own content stay as they were.
  touch.log shows what was found on such a drag: style=ipad, named, window, mac or unread. No app names;
  Troubleshoot only, as before. No new preference, timer or driver access, nothing at sleep or wake. The pane's
  switch is the same one (TouchCatalyst), to be called "Touch in iPad-style apps".
  Version 2.9.19 is kept for the menu bar items round, which is made apart from this one.
  Not run on the laptop yet. The first touch log should show style=ipad in Home and Weather.

One shared helper file brought level with the Acer package (xps-1231l, 31 Dec 2026)
  owner, 31 Dec: an old restart driver of the Acer is to be gone from all packages, with every mention, test
  and guard. The XPS never used it; its name stood in one file only: prebuilt/extras/machine-kind.sh, the helper
  shared with the Acer package that tells the updater and the log collectors which kind of machine this is. It
  held a function to remove that driver, which nothing on the XPS ever called. The file is now the Acer package's
  new one, byte for byte (6819e2cb), without it. Nothing else in the XPS sources, scripts, gates or READMEs names
  the driver, and this paragraph leaves the name out on purpose.
  The XPS copy was older than the Acer's (807879e8), so three small fixes of 24 Dec come with it: a laptop id that
  OpenCore stored with a closing zero byte is read right, a real Mac ignores an id left by a stick it once started
  from, and a copy of the file without the laptop lists no longer trusts the id alone. The XPS is still found by
  its host bridge (1028:06e4), as before. Legacy Software Update needs the new sum (1.3.6.12).

Defaults for what works, a tidier installer, one menu bar item each (xps-1231m, 31 Dec 2026)
  owner, 31 Dec
  .
  Defaults. The Wi-Fi thread's round xps-eco-on1 switches two rows of Advanced, Extra Options on by default: "Move
  between mesh routers" (ticked on the laptop and felt great) and "AirDrop without a Wi-Fi network" (ran in every
  good AirDrop and Universal Control session). Both need the newer AirDrop driver. Install XPS EFI 2.9.24 brings
  such a new default to a laptop that is set up already, once: the row joins the saved list, the summary says "Now a
  default, switched on once", and "/Library/Application Support/XPSSMC/efi-options.txt" keeps the rows this laptop
  has been offered ("wxseen he,cc,..."). A row switched off in Extra Options afterwards stays off; so does a list
  set to nothing, a quick change and Put Back. A row that needs the newer AirDrop driver waits until that is on.
  Still options, off: Watch unlock (the driver was never asked for a distance in any log, and it is less secure than
  on a Mac), Sidecar single frames and the airplane key row (never run here), the rows that switch something off
  or slow the start, and rows for cards this laptop does not have.
  Tidier. Three rows left the list with xps-eco-on1 (Fresh Bluetooth start, Old Bluetooth behaviour after sleep,
  AirDrop on the AC 9260). A list saved by an older installer may still name one; the installer used to stop with
  "Wi-Fi choice refused" then. Now it leaves the row out and says "No longer an option, left out: ...". "Test
  Add-ons" is called "Add-ons": the three that come on by themselves are first (graphics idle, Bluetooth after
  sleep, real battery percentage), then the ones waiting for their first run, the one that went off again last.
  Menu bar (pane 2.13.65 and XPSSMC Monitor 2.9.21, the pane thread's round menus1): the menu bar has one Processor,
  one Graphics and one Battery item: load or charge is the filled graph, temperature or power the line. Graphics
  lists the apps using the graphics chip.
  Standing note for every image: before it is built, look for newer releases and forks of the fixes it carries, and
  read what changed before taking one: OpenCore and the Lilu plugins, the Intel Wi-Fi driver and its AirDrop forks,
  IntelBluetoothFirmware and IntelBTPatcher, the Bluetooth advertising fix, IntelBTWakeFix, IOAudioHDA, NVMeFix,
  C-State Analyzer, VacuumTube. The wireless list is kept by the Wi-Fi research thread, the rest by XPS parity.
  Checked on a copy: 26 small tests in bash 3.2.57 and 5, test installs in Release and Troubleshooting with
  ocvalidate. Not run on the laptop yet.

IntelSpeedShiftEPP off again (xps-1231b, 31 Dec 2026; Install XPS EFI 2.9.20)
  It was a default since 30 Dec, as a test. Result in the logs of 31 Dec: on battery macOS (its own processor power
  management) writes the energy preference of the Processor choice back within seconds. The add-on read 128 where it
  asks for 176 in 4 of 5 battery bundles, with 719 corrections in 42 minutes in one of them: no saving that shows,
  only more wake-ups. A second writer would lose the same way, so nothing of ours writes that register either.
  The next install switches it off once and says so in its summary (mark "eppoff 1231" in efi-options.txt). It no
  longer comes on by itself. It stays under Advanced, Test Add-ons, and On there stays on. Never on a rescue USB.
  What saves power on battery on this laptop is macOS's own Low Power Mode (System Settings, Battery): pmset lists
  it, and with it the processor's limits read 20 / 25 W. The Test Add-ons window names what still comes on once:
  graphics idle, battery percentage, Bluetooth after sleep.

Screen back sooner after sleep, as a test add-on (xps-1231c, 31 Dec 2026; XPSTBWake 1.0.0, Install XPS EFI 2.9.21)
  At every wake Apple's Thunderbolt driver waits a fixed second for links to come up (IOThunderboltSwitch::wakeAllPorts),
  also with nothing plugged in, and the graphics chip is held until Thunderbolt is restored: 1005 to 1019 ms in every
  wake of six bundles, 26 to 31 Dec. XPSTBWake (ours, a Lilu plugin by the hibernate thread, source in
  thirdparty/tbwake/source) ends that wait once the Thunderbolt chip's firmware is up, when nothing was connected as
  the laptop went to sleep. Anything connected, or any doubt: Apple's full second. It writes nothing to the chip.
  It has NEVER run on the laptop, so it ships off: Install XPS EFI, Advanced, Test Add-ons, "Screen back sooner after
  sleep". macOS 15 and 26. Off for one start: boot-arg -xtbwoff. Never on a rescue USB. To judge it: property
  "xps-tbwake" on the Thunderbolt controller (NHI0) after a wake, and the wake time in the logs.
  The same round gives the Wi-Fi extra options room for 48 rows (was 32; EXTRAS.tsv had reached 31).

Fuller bass on the built-in speakers: on by default, and with IOAudioHDA too (xps-spkbass2, 31 Dec 2026)
  owner, 31 Dec
  . Why: the box in Install XPS EFI read alc-layout-id, which only AppleALC writes, so with IOAudioHDA
  it always opened empty; and IOAudioHDA played the speakers flat, so the setting did nothing.
  Now the box reads layout-id as well and is on by default: once on a laptop that is set up already (mark
  "bassdefault 1231" in efi-options.txt), and off stays off. In Terminal: XPSSMC_SPKBASS=1 or 0.
  IOAudioHDA "2.0.1 XPS 2" (complete source beside it, GPL-3.0) shapes the built-in speakers itself: a low cut at 95 Hz,
  a small dip at 900 Hz, up to 4.8 dB more around 240 Hz. The added bass steps back before full scale and nothing is
  clipped. Below full volume the samples get up to 6 dB of room and the amp makes up for it, so loud music keeps its
  bass; the loudness follows the slider as before. It works on the samples only, with no codec commands of its own.
  Headphones have their own converter and device and are bit for bit the same; helper 1.9 is unchanged.
  Switch: layout-id 16 = off, else on. For one start: boot argument iahda-fullbass=0 or 1. In the logs: ioreg
  IOAudioHDASpeakerSound, "fuller bass" or "plain", and after playing how far the bass stepped back.

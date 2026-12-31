# Payload xps-wifi6 (16 Dec 2026): Wi-Fi 6 / 6E card choice for the XPS 15 9550

Owner ask (16 Dec): an option for every Intel Wi-Fi 6 card that fits and works in the XPS, using the new
methods. Same shape as the Acer device options: one config holds every choice, tagged " [opt wlmode=...]" at the end
of each Kernel > Add Comment; the installer turns on the picked set. All choices are rootless.

## Cards (CARDS.tsv)
ac9260 (as shipped), ax200, ax1650 (Killer AX1650x/w = AX200), ax210, ax1675 (Killer AX1675x/w = AX210).
The 9550's slot is M.2 2230 key E with PCIe + USB; HM170 has no CNVi, so AX201, AX211, AX101, AX411, 9560 and the
Killer i/s models can't work and are not offered. BE200 is Wi-Fi 7 and needs a 12th-gen+ platform: left out.
Bluetooth needs nothing new: IntelBluetoothFirmware 2.5.3 (lshbluesky) carries AX200 (8087:0029) and AX210 (8087:0032)
firmware, and their Bluetooth uses the same HS04 port already mapped internal in USBPorts.kext.
6E cards: the 9550's antennas are dual-band, so 6 GHz will be weak or absent.

## Every card that fits (owner device rule 16 Dec)
CARDS.tsv lists all 16 M.2 2230 key-E options with support text; nothing is greyed out. Factory: Killer 1535 (QCA6174,
no macOS driver) or Intel AC 8260. Preselect: the detected card, else the AC 8260 (default 1: the factory card that has
a driver). `detect` now finds Intel, Broadcom (14e4) and Qualcomm Atheros (168c) cards, subsystem-specific rows first.
Column 7 says which drivers give Wi-Fi for the card; `apply` prints a Note when the picked driver gives none (e.g. BE200
needs Experimental; Broadcom, Killer 1535 and CNVi cards get none on 15/26). Broadcom cards: native up to macOS 13,
on 14+ only with OCLP Modern Wireless root patches, which the XPS doesn't apply. Extras are Intel-only (reason "Intel
cards only." for the others).

## Driver choices (MODES.tsv)
- standard: today's laobamac AirportItlwm + IntelBTPatcher (release). itlwm_he=1 is set only for AX cards.
- airdrop: ForbiddenItlwm 0.7.0-beta.4 + BTLEAdvFixup, IntelBTPatcher off, boot-args -btleadv -btleadvlocalkeys
  -btleadvirklist (AirDrop both ways, Handoff, iMessage, Instant Hotspot on Tahoe). AX cards only; on the AC 9260 it is
  plain Wi-Fi. Verified macOS builds: 26.7-26.7.4 (25G229/241/330/332/342/416/422/424) and 15.7.3-15.8.3; other builds
  get plain Wi-Fi. Dev track.
- eric: Eric-AirportItlwm FIX31-20261109 (newest published release; one Sequoia + one Tahoe kext) + Eric-BlueToolFixup
  2.8.1 in place of BlueToolFixup, IntelBTPatcher off. Every card (9260/AX200/AX210 IDs are in its Info.plist), WPA3,
  measured by its author on 26.7.3. No AirDrop: AWDL and the 15.4/26.4 kext split only exist in source after FIX31
  (tag FIX32-20261201 has no release, so the API 404s). -itlawdl is not used. Dev track.
  Correction 16 Dec: earlier versions of this payload named FIX32 and four kexts; that release does not exist.
macOS 15.0/15.1 have no Intel Wi-Fi in any choice (the laobamac Sequoia kext needs 15.2 too).

## Extra options per card (EXTRAS.tsv, owner ask 16 Dec)
Each card has a Show/Hide "Extra options" section. `xps-devopt.sh list` prints E lines (card, driver, id, label,
available 1/0, default, kind, note) for every card x driver. Show the available rows as switches for the picked card
and driver; under the window's one "Show unavailable options" switch, show the rest dimmed with the note as the reason
(same rule as the redesign thread's helper). Changing the card or driver pop-up re-filters the rows.
Pick string: `wx=he,cc:AU,wpa3,...` (`default` = rows with default 1, which is today's behaviour: Wi-Fi 6 speed on AX
cards; `none` = no extras). The record in NVRAM xps-devices keeps every asked-for extra, so an extra the new card or
driver can't use comes back when you switch back. The installer prints which asked-for extras were not used and why.
Extras: Wi-Fi 6 speed (AX), Country code (all), two router fixes (20 MHz on 2.4 GHz, no 802.11ac; all), faster Wi-Fi
after opening the lid (ForbiddenItlwm, all cards), WPA3, Wi-Fi off for the airplane key, AirDrop off and a driver log
(ForbiddenItlwm on AX), Eric driver log, Bluetooth power saving (IntelBluetoothFirmware 2.5.4 as
IntelBluetoothFirmware_254.kext, swapped with the stock one; fold adds it only if the bundle is in Kexts), AirPods
sound fix (kind "shared": show the existing Bluetooth box's switch here, this script never touches -btlfxa2dpcheck),
and "AirDrop on the AC 9260" (never available yet: no released driver). For the AC 9260 that leaves country code,
both router fixes, faster lid wake (AirDrop driver), Eric log, Bluetooth power saving and the AirPods fix.
Every boot-arg was checked in the driver sources (laobamac itlwm, Eric FIX31, ForbiddenItlwm main). Ship EXTRAS.tsv
beside xps-devopt.sh (it reads it from its own folder; XPS_EXTRAS overrides for tests).

## Files
- xps_wifi_fold.py <config.plist> <Kexts>: build time (make-xps-efi / build-xps, after the kexts are copied, before
  ocvalidate). Retags AirportItlwm, AirportItlwm_Tahoe, IntelBTPatcher (standard) and BlueToolFixup (standard,airdrop),
  adds the new entries disabled, adds NVRAM xps-devices "wifi=auto wlmode=standard" (+ Delete). A choice whose kexts
  are missing is left out. Idempotent. Default boot = exactly today's config.
- xps-devopt.sh list|detect|apply: install time, PlistBuddy reads + plutil -replace writes (any plist layout).
  `apply <config> "wifi=ax210 wlmode=airdrop"` (wifi=auto detects from ioreg; a slot left out stays as it is).
  Refuses unknown options (exit 4), and refuses to write if IntelBTPatcher and BTLEAdvFixup or two BlueToolFixups would
  both load (exit 5, config untouched). Prints "  Devices (picked): Wi-Fi: ...; Driver: ...".
- get-wifi6-kexts.command: Mac only, downloads the three release sets and lists the kexts inside.
- ../../tests/run-xps-wifi6.sh <EFI> <ocvalidate>: cloud test (stand-ins for PlistBuddy/plutil/ioreg).

## Kext bundle names the fold expects (copy/rename into EFI/OC/Kexts)
| bundle | from | range |
|---|---|---|
| ForbiddenItlwm_Sequoia.kext / ForbiddenItlwm_Tahoe.kext | ForbiddenItlwm.kext, Sequoia / Tahoe build | 24.2.0-24.99.99 / 25.0.0-25.99.99 |
| BTLEAdvFixup_Sequoia.kext / BTLEAdvFixup_Tahoe.kext | BTLEAdvFixup.kext, Sequoia / Tahoe build | same |
| EricItlwm_Sequoia.kext / EricItlwm_Tahoe.kext | AirportItlwm.kext from FIX31-20261109's macOS15 / macOS26 Release zip | 24.2.0-24.99.99 / 25.0.0-25.99.99 |
| BlueToolFixup_Eric.kext | Eric-BlueToolFixup 2.8.1 BlueToolFixup.kext | 21.0.0+ |
The fold reads CFBundleExecutable from each bundle, so renamed folders are fine.

## Wiring asked of the parity thread
1. make-xps-efi / build-xps: run the fold; gate with run-xps-wifi6.sh-style checks (ocvalidate per pick).
2. install-xps-efi: XPSSMC_PRESET_DEVICES="wifi=<card> wlmode=<mode>" | standard | unset (= unchanged) ->
   xps-devopt.sh apply on the ESP config. Log the "Devices (picked)" line.
3. Install XPS EFI: two pop-ups from `list` (Wi-Fi card, Wi-Fi driver), card pre-selected from `detect`; show the note
   column next to the driver (grey caution text, still pickable). NSSwitch rules don't apply (pop-ups).
4. Before a macOS update with wlmode=airdrop: ForbiddenItlwm says boot once without -btleadv (patched bluetoothd pages
   can fail an incremental update). Legacy Software Update / the pane should offer "apply wlmode=standard for the
   update" and put the pick back after.
5. Collect Logs: patch_collect_btcheck.py (one level up) adds bluetooth-patterns.txt with driver state and xps-devices.
Cloud test 16 Dec: fold idempotent, folded config and all 15 card x driver picks ocvalidate-clean (1.0.9), invariants
per Darwin 24.0-25.9 hold, standard->airdrop->standard round trip restores the kexts, unknown option refused, detect
right for all five cards. Not run: real PlistBuddy/plutil/ioreg (Mac), any boot.

## Checksums
GitHub release pages and the API are blocked from the cloud, so no sha256 can be taken here. On the Mac, take it from
the API's `assets[].digest` ("sha256:...") for each asset and check the downloaded zip against it before pinning.

# Wi-Fi, Bluetooth, AirDrop

All of this is about the **Intel AX200** (AX1650, AX210 and AX1675 should be alike, not tried). You choose the driver in **Install XPS EFI**, at *Wi-Fi*.

| Driver | What it is | Pick it when |
|---|---|---|
| **AirDrop** (default) | [ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm) with our patches, and BTLEAdvFixup for Bluetooth | You want AirDrop, Universal Control and the rest |
| **Standard** | [AirportItlwm](https://github.com/OpenIntelWireless/itlwm) | Before a macOS update, for the macOS installer, or when something misbehaves |
| **Experimental** | [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) | You are curious |

On the real laptop, **AirDrop** has been in use since 23 December 2026, on macOS 26.7.4 and 26.7.5. **Standard** ran before that, on 26.7.3 and 26.7.4. **Experimental** isn't in any log from it.

## Before every macOS update

Pick **Standard**, install, restart, then update. The AirDrop driver uses parts of macOS that change from version to version. On an unknown version it leaves AirDrop off, but an update can fail while it is loaded.

## Options beside Wi-Fi

| Option | Default | |
|---|---|---|
| Wi-Fi 6 speed | on | |
| Country code | not set | Pick yours |
| Router fix: 20 MHz on 2.4 GHz | on | Steadier Bluetooth next to 2.4 GHz Wi-Fi |
| WPA3 networks | on | With routers that offer the newer WPA3 handshake (hash-to-element). On others, like the one the laptop uses, this version joins with WPA2. A newer driver joined there with WPA3, also after a wake, and is planned for the next release |
| Newer AirDrop driver | on | Universal Control was proven with this one |
| Steadier Universal Control | on | |
| Move between mesh routers | on | In use at home, the logs don't show a move itself yet |
| Wi-Fi and card reader link power saving | on | |
| Sidecar picture as single frames | off | Leave it off: wireless Sidecar worked on the laptop without it (1 January 2027, macOS 26.7.5) |
| Apple Watch unlock | off | Works on the laptop with a paired watch. It is less secure than a real Mac, because the distance to the watch is not really measured |

## Good to know

- Other people nearby can see the laptop in AirDrop, as with any Mac. Set AirDrop to *Contacts Only* or *No One* if you don't want that.
- **Bluetooth acts up after changing drivers or systems?** Shut down, take the charger off, wait half a minute, and start. The card keeps its old firmware over a restart, and only a real power-off clears it.
- AirDrop off, Wi-Fi stays: boot argument `-itlawdloff`. The Bluetooth part off: `-btleadvoff`.

## Dell's own card (DW1830, Broadcom)

macOS 14 removed the driver for it. The installer knows how to use Broadcom cards, but needs four files that aren't in this package: `IOSkywalkFamily.kext`, `IO80211FamilyLegacy.kext` and `AirPortBrcmNIC-Tahoe.kext` are Apple's, and `SimpleBCM.kext` has no licence. OpenCore Legacy Patcher brings the Apple files and can install them as root patches, which is a way we have not tried on this laptop. Bluetooth on the Broadcom card uses BrcmPatchRAM, which is included.

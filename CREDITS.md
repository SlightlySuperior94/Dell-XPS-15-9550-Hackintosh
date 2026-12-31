# Credits and licences

What this project wrote itself is under the BSD 3-Clause licence in [LICENSE](LICENSE). Everything below belongs to its makers and keeps their licence. The texts are in the folder `Licences` of the download ([here](source/XPSSMC/tools/release-extras/Licences) in the repository).

**Source code of the GPL drivers.** The links below are the exact sources of the released files. For the ones we changed, our patch or the full changed source is in this repository, at the place in the last column.

## Starting the laptop

| Part | By | Licence |
|---|---|---|
| [OpenCore 1.0.9](https://github.com/acidanthera/OpenCorePkg) with OpenHfsPlus, Ext4Dxe, AudioDxe and its tools | acidanthera | BSD 3-Clause |
| btrfs driver | [rEFInd](https://sourceforge.net/projects/refind/) by Roderick W. Smith and others | GPL |
| [CrScreenshotDxe](https://github.com/LongSoft/CrScreenshotDxe) | Nikolaj Schlej, acidanthera | BSD 2-Clause |

## Drivers

| Part | By | Licence | Changed by us |
|---|---|---|---|
| [Lilu](https://github.com/acidanthera/Lilu), [VirtualSMC](https://github.com/acidanthera/VirtualSMC), [WhateverGreen](https://github.com/acidanthera/WhateverGreen), [RestrictEvents](https://github.com/acidanthera/RestrictEvents), [CryptexFixup](https://github.com/acidanthera/CryptexFixup), [HibernationFixup](https://github.com/acidanthera/HibernationFixup), [RTCMemoryFixup](https://github.com/acidanthera/RTCMemoryFixup), [DebugEnhancer](https://github.com/acidanthera/DebugEnhancer), [BrightnessKeys](https://github.com/acidanthera/BrightnessKeys), [CPUFriend](https://github.com/acidanthera/CPUFriend) | acidanthera, vit9696, lvs1974, khronokernel, zhen-zen, PMheart, usrsse2 | BSD 3-Clause | |
| [FeatureUnlock](https://github.com/acidanthera/FeatureUnlock) 1.3.1 | Mykola Grymalyuk, vit9696 | BSD 3-Clause | A later community build than the last official one |
| [AppleALC](https://github.com/acidanthera/AppleALC) 1.9.9 | acidanthera | BSD 3-Clause | A speaker setting with fuller bass (layout 99): `thirdparty/dortania-1216/APPLEALC-SPKBASS.txt` |
| [NVMeFix](https://github.com/acidanthera/NVMeFix) | acidanthera; C++ work by amane1234 | BSD 3-Clause | `thirdparty/nvmefix-xps` |
| [AMFIPass](https://github.com/dortania/OpenCore-Legacy-Patcher) 1.4.1 | Dhinak G | OpenCore Legacy Patcher licence | |
| [VoodooPS2](https://github.com/acidanthera/VoodooPS2) | RehabMan, acidanthera and others | APSL 2.0, GPL-2.0 | |
| [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) and VoodooI2CHID 2.9.1 | Alexandre Daoud, Kishor Prins, zhen-zen and others | GPL-3.0 | One setting in VoodooI2CHID's Info.plist, so that it takes only I2C devices |
| [VoodooInput](https://github.com/acidanthera/VoodooInput) | Kishor Prins, acidanthera | GPL-2.0 | |
| [RealtekCardReader](https://github.com/0xFireWolf/RealtekCardReader) and [Friend](https://github.com/0xFireWolf/RealtekCardReaderFriend) | FireWolf | BSD 3-Clause | Memory access through VT-d: `rtsx` |

## Wi-Fi and Bluetooth

| Part | By | Licence | Changed by us |
|---|---|---|---|
| [itlwm and AirportItlwm](https://github.com/OpenIntelWireless/itlwm) | zxystd, OpenIntelWireless | GPL-2.0 | |
| AirportItlwm for macOS 26 | [laobamac](https://github.com/laobamac/itlwm) | GPL-2.0 | |
| [ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm) | retropineaple and contributors | GPL-2.0 | `thirdparty/wifi6/forbidden-xps1.patch`, `forbidden-xps2.patch` |
| BTLEAdvFixup | the same | GPL-3.0 | `thirdparty/wifi6/btleadv-xps.patch` |
| [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm), [Eric-BlueToolFixup](https://github.com/Ersiter/Eric-BlueToolFixup) | Ersiter | GPL-2.0 | |
| [IntelBluetoothFirmware](https://github.com/OpenIntelWireless/IntelBluetoothFirmware) and IntelBTPatcher, [2.5.4](https://github.com/lshbluesky/IntelBluetoothFirmware) | zxystd, OpenIntelWireless, lshbluesky | GPL-3.0 | `thirdparty/wifi6/intelbluetooth-xps.patch` |
| [BrcmPatchRAM and BlueToolFixup](https://github.com/acidanthera/BrcmPatchRAM) | RehabMan, headkaze, acidanthera | GPL-2.0 | |
| [AirportBrcmFixup](https://github.com/acidanthera/AirportBrcmFixup) | lvs1974 | BSD 3-Clause | |
| [IntelBTUnified](https://github.com/laguillo/IntelBTUnified) | laguillo | GPL-3.0 | |
| [IntelBTWakeFix](https://github.com/brkbrlz16/IntelBTWakeFix) | brkbrlz16 | MIT | |
| Firmware for Intel's cards | Intel | Intel's own terms, in the folder | |

## Sound, tools and apps

| Part | By | Licence | Changed by us |
|---|---|---|---|
| [IOAudioHDA](https://github.com/chris1111/IOAudioHDA) | chris1111 | GPL-3.0, parts APSL | Headset and bass: full source in `thirdparty/addons/IOAudioHDA-2.0.1-XPS2-source.tgz` |
| [C-State Analyzer](https://github.com/maddog860/C-State-Analyzer) | maddog860 | MIT | |
| [VacuumTube](https://github.com/shy1132/VacuumTube) | shy | MIT | |
| [curl](https://curl.se), [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) | their contributors | curl licence, Apache-2.0 | |
| [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) (only for building) | Apple, acidanthera | APSL 2.0 | |
| Measured colour profile of the 4K screen | Dagor, from the collection in [wmchris' 9550 repository](https://github.com/wmchris/DellXPS15-9550-OSX) | Public domain by its own note | The other profiles are computed from it |

## Acknowledgements

This product includes software developed by Dortania and OpenCore Legacy Patcher contributors.

We learned a great deal from [Dortania's guides](https://dortania.github.io), from [wmchris](https://github.com/wmchris/DellXPS15-9550-OSX) and the others who had macOS on this laptop years ago, from the Linux drivers for the same hardware, and from the README of [jlempen's Surface Laptop 3 project](https://github.com/jlempen/Surface-Laptop-3-OpenCore), which showed how a page like this should look.

The parts that are not included are listed on the [main page](README.md#not-included-and-where-to-get-it).

Is something of yours here without the right credit, or would you rather not have it here? Open an issue and it will be put right.

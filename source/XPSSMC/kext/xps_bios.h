/*
 * xps_bios.h - the BIOS settings XPSSMC may change through Dell SMBIOS tokens (owner, 20 Nov 2026
 *). Shared by the kext (which only accepts these) and the preference pane
 * (which only shows the ones this BIOS's token table has). Token ids and meanings: libsmbios doc/token_list.csv.
 * Left out on purpose: Secure Boot, boot mode, SATA mode, TPM, USB controller / keyboard / charger off - one wrong
 * pick there and OpenCore or the laptop does not come back without a trip into BIOS setup.
 */
#ifndef XPS_BIOS_H
#define XPS_BIOS_H

typedef struct {
	const char *group, *name;
	unsigned char n;
	unsigned short tok[4];
	const char *opt[4];
	const char *help;
	signed char on;                                /* the pane's switch: on = this option (-1: a pop-up, for settings
	                                                  with more than on / off). UI round 3 (owner, 10 Dec
	                                                  ): every on / off setting is a switch; the
	                                                  2.7.1 rule "one on / off pop-up per card stays" no longer applies */
	const char *chk;                               /* the switch's short title (the pane may give it a plainer one) */
} XpsBiosSetting;

static const XpsBiosSetting kXpsBios[] = {
	{"Keyboard", "Function keys", 2, {0x033D, 0x033E}, {"F1 - F12 first", "Media keys first"},
	 "What the top row of keys does when you press it on its own.\nF1 - F12 first: the keys are F1 to F12; hold Fn for volume, brightness and so on.\nMedia keys first: the keys do volume, brightness and so on; hold Fn for F1 to F12.\nNot sure? Leave it.", -1, 0},
	{"Keyboard", "Fn Lock", 2, {0x0401, 0x0402}, {"On", "Off"}, "Lets Fn + Esc swap the top row between F1 - F12 and the media keys.\nRecommended: On. It changes nothing until you press Fn + Esc.", 0, "Fn Lock"},
	{"Keyboard", "Fn lock mode", 2, {0x0403, 0x0404}, {"Enabled", "Disabled"}, "Which way the top row starts when Fn Lock is on.\nNot sure? Leave it.", 1, "Fn lock mode"},
	{"Keyboard", "Num Lock at start", 2, {0x0042, 0x0043}, {"On", "Off"}, "Whether Num Lock is on when the laptop starts. This keyboard has no number pad, so it hardly matters.\nNot sure? Leave it.", 0, "Num Lock at start"},
	{"Power", "USB PowerShare", 2, {0x0235, 0x0236}, {"On", "Off"}, "Lets the USB port marked with a battery charge your phone while the laptop is off or asleep. Uses a little battery.\nNot sure? Leave it.", 0, "USB PowerShare"},
	{"Power", "Wake on USB", 2, {0x0147, 0x0146}, {"On", "Off"}, "Lets a USB keyboard or mouse wake the laptop from sleep. On can make it wake by itself when a mouse is bumped.\nNot sure? Leave it.", 0, "Wake on USB"},
	{"Power", "USB wake from hibernate", 2, {0x03BF, 0x03C0}, {"On", "Off"}, "Lets a USB keyboard or mouse wake the laptop from deep sleep (hibernation).\nNot sure? Leave it.", 0, "Wake from hibernate"},
	{"Power", "Lid switch", 2, {0x0453, 0x0454}, {"On", "Off"}, "Whether the laptop reacts to the lid: sleeps when closed, wakes or turns on when opened.\nRecommended: On. Off means closing the lid does nothing.", 0, "Lid switch"},
	{"Power", "Block sleep", 2, {0x02E5, 0x02E4}, {"On", "Off"}, "On stops the laptop from ever sleeping (the BIOS refuses sleep). Only for special uses.\nRecommended: Off.", 0, "Block sleep"},
	{"Power", "Advanced battery charging", 2, {0x0375, 0x0374}, {"On", "Off"},
	 "Dell's battery-care mode: charges slowly and at night so the battery lasts more years. Its hours are set in BIOS setup (F2).\nNot sure? Leave it.", 0, "Advanced charging"},
	{"Power", "Peak Shift", 2, {0x036D, 0x036C}, {"On", "Off"}, "Runs from the battery during set hours to save mains power. The hours are set in BIOS setup (F2).\nRecommended: Off.", 0, "Peak Shift"},
	{"Performance", "SpeedStep", 4, {0x00F0, 0x00EE, 0x00EF, 0x00ED}, {"Automatic", "Maximum performance", "Maximum battery", "Off"},
	 "Lets the processor slow down when there is little to do, to save battery and heat.\nRecommended: Automatic. The other choices make the laptop hotter or slower.", -1, 0},
	{"Performance", "C-states", 2, {0x024B, 0x024C}, {"On", "Off"}, "Lets the processor rest between tasks. Off makes the laptop hotter and louder, drains the battery and can stop sleep from working.\nRecommended: On.", 0, "C-states"},
	{"Performance", "Turbo Boost", 2, {0x01EB, 0x01EA}, {"On", "Off"}, "Lets the processor run faster than its normal speed when it is busy. Off is cooler and quieter but slower.\nRecommended: On.", 0, "Turbo Boost"},
	{"Performance", "Hyper-Threading", 2, {0x00D1, 0x00D2}, {"On", "Off"}, "Lets each of the 4 processor cores do two things at once (8 threads). Off is a little cooler but slower.\nRecommended: On.", 0, "Hyper-Threading"},
	{"Performance", "Multi-core", 2, {0x014D, 0x014C}, {"All cores", "One core"}, "Unchecked leaves only one processor core working - much slower. Only for fault finding.\nRecommended: checked.", 0, "All cores"},
	{"Performance", "Virtualization (VT-x)", 2, {0x014B, 0x014A}, {"On", "Off"}, "Needed to run virtual machines (Parallels, VMware, VirtualBox, Docker). Harmless when you do not use them.\nRecommended: On.", 0, "VT-x"},
	{"Performance", "VT for Direct I/O", 2, {0x0205, 0x0204}, {"On", "Off"}, "VT-d, the processor's device memory protection. This EFI is set up with it on; Wi-Fi and the SD reader expect it.\nRecommended: On. Changing it can stop Wi-Fi working.", 0, "VT-d"},
	{"Performance", "Fan control override", 2, {0x02FE, 0x02FD}, {"Off", "On"}, "Checked runs both fans at full speed all the time - loud. Unchecked lets the laptop decide.\nRecommended: unchecked. Fan control in Power & Cooling is the gentler way.",
	 1, "Fans at full speed"},
	{"Devices", "Wireless LAN", 2, {0x0180, 0x017F}, {"On", "Off"}, "The Wi-Fi card itself. Off removes it completely at the next start (no Wi-Fi until it is turned back on here or in BIOS setup).\nRecommended: On. To just turn Wi-Fi off, use Fn + PrtScr or the Wi-Fi menu.", 0, "Wireless LAN"},
	{"Devices", "Bluetooth", 2, {0x0152, 0x0153}, {"On", "Off"}, "The Bluetooth radio itself. Off removes it at the next start (no Bluetooth mouse, keyboard or headphones).\nRecommended: On.", 0, "Bluetooth"},
	{"Devices", "Camera", 2, {0x0285, 0x0286}, {"On", "Off"}, "The built-in camera. Off removes it at the next start, for privacy.\nNot sure? Leave it.", 0, "Camera"},
	{"Devices", "Microphone", 2, {0x01DF, 0x01DE}, {"On", "Off"}, "The built-in microphone. Off removes it at the next start, for privacy.\nNot sure? Leave it.", 0, "Microphone"},
	{"Devices", "SD card reader", 2, {0x0214, 0x0213}, {"On", "Off"}, "The SD card slot. Off removes it at the next start.\nRecommended: On.", 0, "SD card reader"},
	{"Devices", "Media card", 2, {0x0294, 0x0295}, {"On", "Off"}, "The SD card slot (a second switch for it on some BIOS versions). Off removes it at the next start.\nRecommended: On.", 0, "Media card"},
	{"Devices", "Unobtrusive mode", 2, {0x034E, 0x034D}, {"Off", "On"}, "When checked, Fn + Shift + B turns every light and sound off at once (screen, keyboard light, speakers).\nNot sure? Leave it unchecked.",
	 1, "Unobtrusive mode"},
	{"Thunderbolt", "Thunderbolt", 2, {0x03A2, 0x03A3}, {"On", "Off"}, "The Thunderbolt part of the USB-C port. Off leaves the port as plain USB-C.\nNot sure? Leave it.", 0, "Thunderbolt"},
	{"Thunderbolt", "Security level", 4, {0x03C5, 0x03C1, 0x03C2, 0x03C3},
	 {"No security", "User authorization", "Secure connect", "DisplayPort only"}, "Which Thunderbolt devices may connect without being approved first.\nNot sure? Leave it. Some choices stop docks or displays from working.", -1, 0},
	{"Thunderbolt", "Boot support", 2, {0x0440, 0x0441}, {"On", "Off"}, "Lets the laptop start from a Thunderbolt drive or dock.\nNot sure? Leave it.", 0, "Boot support"},
	{"Thunderbolt", "Pre-boot modules", 2, {0x0442, 0x0443}, {"On", "Off"}, "Lets Thunderbolt devices work before macOS starts (for example a dock's keyboard at the boot picker).\nNot sure? Leave it.", 0, "Pre-boot modules"},
	{"Boot", "Fastboot", 3, {0x00EA, 0x00EB, 0x00EC}, {"Minimal", "Thorough", "Automatic"}, "How much the laptop checks itself when it starts. Minimal starts fastest; Thorough checks everything and is slower.\nNot sure? Leave it.", -1, 0},
	{"Boot", "Extend POST time", 3, {0x03C6, 0x03C7, 0x03C8}, {"0 s", "5 s", "10 s"}, "Adds a few seconds at power on, to make it easier to press F2 (BIOS setup) or F12 (boot menu).\nNot sure? Leave it at 0 s.", -1, 0},
};
#define XPS_BIOS_COUNT ((int)(sizeof(kXpsBios) / sizeof(kXpsBios[0])))

#endif

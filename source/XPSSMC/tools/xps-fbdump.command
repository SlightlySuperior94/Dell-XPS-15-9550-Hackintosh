#!/bin/sh
# xps-fbdump.command - what the Intel graphics driver is actually doing on the XPS 15 9550 (25 Nov 2026).
# Read-only: writes one text file to the ~/XPS-fbdump-<time>.txt and changes nothing.
#   sh xps-fbdump.command
# Contents: the IGPU device properties as the driver sees them (platform id, device id, every framebuffer-* patch),
# each AppleIntelFramebuffer connector (index, port, pipe, type, flags, whether a display is on it), the live display
# timing, which Intel graphics kexts are loaded, WhateverGreen's boot-args, and - if a DEBUG WhateverGreen was started
# with -igfxdump - where its binary dump of the framebuffer kext's platform table is (/var/log or /).
PATH=/bin:/sbin:/usr/bin:/usr/sbin
out="$HOME/XPS-fbdump-$(date +%Y%m%d-%H%M%S).txt"
{
	echo "XPS 15 9550 framebuffer dump $(date)"
	sw_vers 2>&1 | tr '\n' ' '; echo; uname -v
	echo "boot-args: $(nvram boot-args 2>/dev/null | cut -f2-)"
	echo
	echo "== IGPU device (PciRoot(0x0)/Pci(0x2,0x0)): properties"
	ioreg -w0 -l -r -n IGPU -d 1 2>/dev/null | grep -E '"(AAPL|device-id|vendor-id|subsystem|model|framebuffer-|enable-|disable-|dpcd|rps|force-online|complete-modeset|agdpmod|hda-gfx|IOName|compatible|revision-id|class-code)' | sed 's/^[ |]*//'
	echo
	echo "== framebuffers (one per connector the driver created)"
	ioreg -w0 -l -r -c AppleIntelFramebuffer 2>/dev/null | grep -E '\+-o |"(connector-type|port-number|av-signal-type|IOFBDependentIndex|IOFBDependentID|AAPL,boot-display|startup-timing|IOFBCurrentPixelClock|IOFBCurrentPixelCount|IOFBConfig|IOFBTransform|IODisplayConnectFlags|built-in|display-link-component-bits|display-pixel-component-bits|display-bpc|IOFBI2CInterfaceIDs)" ' | sed 's/^[ |]*//' | cut -c1-600
	echo
	echo "== displays attached"
	ioreg -w0 -l -r -c IODisplayConnect 2>/dev/null | grep -E '\+-o |"(DisplayProductID|DisplayVendorID|IODisplayPrefsKey|IODisplayConnectFlags|IODisplayEDID)" ' | sed 's/^[ |]*//' | cut -c1-700
	echo
	echo "== accelerator"
	ioreg -w0 -l -r -c IOAccelerator -d 1 2>/dev/null | grep -E '\+-o |"(IOClass|MetalPluginName|PerformanceStatistics|IOGLBundleName|CFBundleIdentifier)" ' | sed 's/^[ |]*//' | cut -c1-900
	echo
	echo "== graphics kexts loaded"
	kextstat 2>/dev/null | grep -i -E 'AppleIntel(KBL|SKL|CFL|ICL)|IOGraphicsFamily|IOAcceleratorFamily|WhateverGreen|Lilu|AppleGraphicsDevicePolicy|AGDC|AppleBacklight' | awk '{ print $6, $7 }'
	echo
	echo "== display modes"
	system_profiler SPDisplaysDataType 2>/dev/null
	echo
	echo "== WhateverGreen -igfxdump files (DEBUG build only)"
	ls -la /AppleIntelFramebuffer* /var/log/AppleIntelFramebuffer* 2>/dev/null || echo "none (start a DEBUG WhateverGreen with -igfxdump to get the kext's own platform table)"
	echo
	echo "== recent graphics messages (last boot)"
	log show --last boot --style compact --predicate 'senderImagePath CONTAINS "AppleIntelKBL" OR senderImagePath CONTAINS "AppleIntelSKL" OR senderImagePath CONTAINS "WhateverGreen" OR eventMessage CONTAINS "igfx"' 2>/dev/null | tail -n 200 | cut -c1-300
} > "$out" 2>&1
echo "Written: $out ($(wc -l < "$out" | tr -d ' ') lines). Put it in the XPS \"New logs\" folder."

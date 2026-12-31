# sh names.sh SOURCE-FOLDER... -- DUMP-FOLDER...   (after mk.py and: gcc -fshort-wchar -w -O1 -U_FORTIFY_SOURCE -fno-builtin names.c -o names)
# the names in the sources (as literals, and one of each kind that is put together) and those in real dumps must all be on the list
S=; while [ $# -gt 0 ] && [ "$1" != -- ]; do S="$S $1"; shift; done
{ for d in $S; do cat "$d"/*.c "$d"/*.inc 2>/dev/null; done | grep -ohE '"([a-z-]+\\\\)?[A-Za-z0-9_-]+\.(txt|bin|aml|rom|bmf)"' | tr -d '"' | sed 's/\\\\/\//' | grep -vE '^00-(removing|running|skip|full-done|cleaned2?)\.txt$|^pad-(before|after)\.txt$|^-|/00-full-done' | sort -u
[ $# -gt 0 ] && shift; for d in "$@"; do ([ -d "$d" ] && cd "$d" && find . -type f | sed 's/^\.\///'); done
for n in ec-0930-0934.bin edid-gpu-01-00-0-1.bin edid-active-2.bin late-edid-active-1.bin late-edid-discovered-3.bin disk-3-identify.bin late-disk-2-identify.bin gpu-bios-chip-01-00-0.bin gpu-bios-vram-01-00-0.bin \
 ethernet-chip-06-00-0.bin wifi-chip-02-00-0.bin vpd-06-00-0.bin wmi-mof-4.bmf spd-a0.bin input-late-6.txt acpi-SSDT.bin acpi-ATKG.bin acpi-A_B_.bin nvme-2-namespace1.bin media-keys-20261223-101500.txt flash-spi.bin.same.txt \
 bios-chip.bin.same.txt rom-top4m.bin.same.txt flash-spi-at-00610000.bin bios-chip-at-00000000.bin rom-top4m-at-003f0000.bin acpi/43-DSDT-CBX3.aml acpi/08-DBGP-.aml acpi/44-FACS.aml acpi-orig/12-SSDT.aml acpi-orig/00-XSDT.aml \
 pciext/3a-1f-7.bin rom/00-02-0.rom vars/Setup-ec87d643.bin vars/a_b-C_d-00000001.bin; do echo $n; done; } | sort -u | ./names

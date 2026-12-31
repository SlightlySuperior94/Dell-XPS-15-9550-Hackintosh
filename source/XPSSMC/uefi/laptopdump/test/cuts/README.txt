The machine gets a -uuid: without one a dump has the laptop id "none" and stays.
Every write of one start played back as a power cut (QEMU with blklogwrites, mtools, OVMF):
  ./go.sh NAME FOLDER_WITH_OLDER_DUMPS MB FATFLAG LaptopDump.efi     (FATFLAG -F for FAT32, - for the default), result in r/NAME.res:
     "without the mark" counts the moments when a name points at freed space that 00-removing.txt doesn't name.
     Known rest: 2 or 3 of about 2000 writes, when a folder grows by one cluster.
  python3 state.py r/NAME N disk.img      the disk as a power cut after N writes left it;  IMG=disk.img NOCOPY=1 ./logrun.sh LaptopDump.efi OUT 0 150  starts from it
  python3 reuse.py disk.img NAME FILE     gives the freed space of NAME to FILE, as OpenCore's log could: FILE must be unchanged after the next starts

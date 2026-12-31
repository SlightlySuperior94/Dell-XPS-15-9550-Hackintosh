# Sleep, hibernation and power

## Sleep

Closing the lid, the Apple menu, and leaving the laptop alone all send it to sleep. Opening the lid or pressing the power button wakes it.

## Hibernation

Sleep costs a little battery. Hibernation costs none: macOS saves its memory to the SSD and the laptop switches off. The next start brings everything back.

On battery it happens by itself, never on the charger:

| Battery when it falls asleep | Hibernates after |
|---|---|
| Over 50 % | 3 hours |
| 20 to 50 % | 1 hour |
| Under 20 % | 2 minutes |

Apple's own way doesn't work on this laptop. [HibernationFixup](https://github.com/acidanthera/HibernationFixup) turns a sleep into a hibernation, and XPSSMC sets the time and passes the key on. With FileVault, with too little free space, or after a hibernation that failed, the laptop uses plain sleep.

To switch it off, use the settings pane, or:

```bash
sudo touch /Library/Preferences/org.xpssmc.hibernate-off
```

Don't add `darkwake` or other sleep boot arguments, and don't change `pmset hibernatemode` by hand. They are set to work together.

## Lower processor voltage

The i7-6700HQ runs cooler and faster with a little less voltage. **100 mV less** is the default from Install XPS EFI (*Advanced > Power > Undervolt*).

| Performance test, on the charger | Speed | Power | Temperature |
|---|---|---|---|
| Dell's own voltage | 2917 MHz | 33.6 W | 97 °C |
| 80 mV less | 3072 MHz | 29.1 W | 88 °C |

Every processor is a little different. After a freeze, or when the processor reports corrected errors, the next start uses 20 mV less, and after the third time it stays off. The first minute after a start and every sleep use Dell's own voltage. The boot argument `-xpssmc-nouv` switches all of it off.

## Battery life

Expect 19 to 27 W in normal use with the 4K screen. The parts outside the processor use most of that, the screen first. What helps: less brightness, Low Power Mode, and *Thunderbolt: Off* in Install XPS EFI if you don't use the port.

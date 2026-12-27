# Canon MC-G01 maintenance-cartridge chip

The MC-G01 board in the provided photo is marked `416RT`. The reference project
for this cartridge identifies that STMicroelectronics marking as an M24C16-R,
a 16-Kbit I2C EEPROM (2048 bytes).

## Contact wiring

The supplied board photo numbers the five contacts left to right. The reported
continuity measurements identify contact 3 as IC pin 5 (SDA), contact 4 as IC
pin 6 (SCL), and contact 5 as IC pin 8 (VCC). Contact 3 is therefore connected,
not unused. Before wiring, establish which of contacts 1 or 2 connects to IC
pin 4 (GND); do not guess the ground connection.

Once GND is confirmed, connect contact 3 to GPIO 4 (SDA), contact 4 to GPIO 5
(SCL), contact 5 to 3V3, and the confirmed GND contact to ESP32 GND. Use two
10 kOhm pull-up resistors, one from SDA to 3.3 V and one from SCL to 3.3 V.
Never apply 5 V. Keep the cartridge chip disconnected from the printer while
it is connected to the ESP32.

## Save a local EEPROM backup

`firmware\esp32c3_reader\esp32c3_reader.ino` is read-only. It waits for a
request, reads all 2048 EEPROM bytes, and sends a binary dump with a CRC32 over
USB serial. `tools\backup_mc_g01.ps1` requests the dump, checks its size and
CRC32, then saves it as a `.bin` file under `backups\`. The backup directory is
git-ignored so the dump stays local.

Arduino CLI is bundled with Arduino IDE on this PC. In PowerShell, compile,
upload, and open the serial monitor using:

```powershell
$cli = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
& $cli compile --fqbn esp32:esp32:nologo_esp32c3_super_mini firmware\esp32c3_reader
& $cli upload -p COM6 --fqbn esp32:esp32:nologo_esp32c3_super_mini firmware\esp32c3_reader
.\tools\backup_mc_g01.ps1 -Port COM6
```

## Reset limitation

The local backup preserves the chip's current state for recovery; restoring
that same image will not reset its counter. A clean image supplied by the user
is stored locally as `reset_image\clean_mc-g01.bin` (2048 bytes, CRC32
`AC34C169`). The file is git-ignored.

The separate `firmware\esp32c3_writer` sketch accepts a restore request only
after the host confirms `FLASH`. Before writing, it checks that the connected
EEPROM's CRC32 matches the selected current-state backup and that the received
image has the expected CRC32. The image is transferred in acknowledged
32-byte chunks. It then writes in EEPROM pages and reads back all 2048 bytes
for verification.

To prepare and run the restore, first connect the **used target chip** using
the contact mapping above; do not leave the clean source chip attached. Then
compile and upload the writer and run the host script:

```powershell
$cli = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
& $cli compile --fqbn esp32:esp32:nologo_esp32c3_super_mini firmware\esp32c3_writer
& $cli upload -p COM6 --fqbn esp32:esp32:nologo_esp32c3_super_mini firmware\esp32c3_writer
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\restore_mc_g01.ps1 `
  -Port COM6 `
  -CurrentBackupPath backups\mc-g01-20261227-152445-719.bin
```

The host script displays the image and backup CRCs and requires typing
`FLASH`. If the live chip's CRC32 does not match the backup, writing is refused.
Do not disconnect power during a write. A final `WRITE_OK` confirms that the
EEPROM read-back matches the clean image.

## References

- [M24C16-R datasheet](https://www.st.com/resource/en/datasheet/m24c16-r.pdf)
- [Canon MC-G01/MC-G02 resetter reference and wiring](https://github.com/wangyu-/canon_mc-g02_resetter)

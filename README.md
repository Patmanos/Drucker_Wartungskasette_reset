# Canon MC-G01 maintenance-cartridge chip

The MC-G01 board in the provided photo is marked `416RT`. The reference project
for this cartridge identifies that STMicroelectronics marking as an M24C16-R,
a 16-Kbit I2C EEPROM (2048 bytes).

## Contact wiring

Viewed from the contact side, in the same orientation as the supplied photo
(contacts numbered left to right):

| Contact | Signal |
| --- | --- |
| 1 | GND |
| 2 | SDA |
| 3 | Not connected |
| 4 | SCL |
| 5 | 3.3 V |

For the ESP32-C3 Super Mini and the read-only sketch:

| ESP32-C3 | Cartridge |
| --- | --- |
| GPIO 4 (SDA) | Contact 2 |
| GPIO 5 (SCL) | Contact 4 |
| GND | Contact 1 |
| 3V3 | Contact 5 |

Use two 10 kOhm pull-up resistors: one from SDA to 3.3 V and one from SCL to
3.3 V. Do not connect 5 V. Leave contact 3 unconnected. The cartridge chip
must be disconnected from the printer while it is connected to the ESP32.

## Read the current EEPROM contents

`firmware\esp32c3_reader\esp32c3_reader.ino` only reads the EEPROM and prints
all 2048 bytes plus a CRC32 to the serial monitor at 115200 baud. It does not
write to the cartridge chip.

Arduino CLI is bundled with Arduino IDE on this PC. In PowerShell, compile,
upload, and open the serial monitor using:

```powershell
$cli = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
& $cli compile --fqbn esp32:esp32:nologo_esp32c3_super_mini firmware\esp32c3_reader
& $cli upload -p COM6 --fqbn esp32:esp32:nologo_esp32c3_super_mini firmware\esp32c3_reader
& $cli monitor -p COM6 --config 115200
```

## Reset limitation

The read-only sketch is a safe first step, not a resetter. Resetting by
restoring an EEPROM image requires a known-good 2048-byte dump from an unused
or otherwise clean MC-G01-compatible chip. The current full-chip dump is not a
reset image, and this repository does not include a clean image. No EEPROM
write firmware is provided until a valid image is available and verified.

## References

- [M24C16-R datasheet](https://www.st.com/resource/en/datasheet/m24c16-r.pdf)
- [Canon MC-G01/MC-G02 resetter reference and wiring](https://github.com/wangyu-/canon_mc-g02_resetter)

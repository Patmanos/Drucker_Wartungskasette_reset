#include <Wire.h>

namespace {

constexpr uint8_t SDA_PIN = 4;
constexpr uint8_t SCL_PIN = 5;
constexpr uint8_t EEPROM_BASE_ADDRESS = 0x50;
constexpr uint16_t EEPROM_SIZE = 2048;
constexpr uint8_t BYTES_PER_LINE = 16;

uint32_t crc32Update(uint32_t crc, uint8_t value) {
  crc ^= value;
  for (uint8_t bit = 0; bit < 8; ++bit) {
    crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320UL : 0);
  }
  return crc;
}

bool readEepromByte(uint16_t address, uint8_t &value) {
  const uint8_t deviceAddress =
      EEPROM_BASE_ADDRESS | static_cast<uint8_t>((address >> 8) & 0x07);

  Wire.beginTransmission(deviceAddress);
  Wire.write(static_cast<uint8_t>(address & 0xFF));
  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  if (Wire.requestFrom(deviceAddress, static_cast<uint8_t>(1), true) != 1 ||
      Wire.available() != 1) {
    return false;
  }

  value = static_cast<uint8_t>(Wire.read());
  return true;
}

void printError(uint16_t address) {
  Serial.print(F("ERROR: EEPROM read failed at 0x"));
  Serial.println(address, HEX);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  const uint32_t serialWaitStart = millis();
  while (!Serial && millis() - serialWaitStart < 5000) {
    delay(10);
  }

  if (!Wire.begin(SDA_PIN, SCL_PIN)) {
    Serial.println(F("ERROR: I2C initialization failed"));
    return;
  }
  Wire.setClock(100000);

  Serial.println(F("M24C16_READ_ONLY_DUMP_V1"));
  Serial.println(F("BEGIN"));

  uint32_t crc = 0xFFFFFFFFUL;
  for (uint16_t address = 0; address < EEPROM_SIZE;
       address += BYTES_PER_LINE) {
    Serial.printf("%04X:", address);
    for (uint8_t offset = 0; offset < BYTES_PER_LINE; ++offset) {
      uint8_t value = 0;
      const uint16_t currentAddress = address + offset;
      if (!readEepromByte(currentAddress, value)) {
        printError(currentAddress);
        return;
      }

      crc = crc32Update(crc, value);
      Serial.printf(" %02X", value);
    }
    Serial.println();
  }

  crc ^= 0xFFFFFFFFUL;
  Serial.printf("CRC32: %08lX\n", static_cast<unsigned long>(crc));
  Serial.println(F("END"));
}

void loop() {
}

#include <Wire.h>

namespace {

constexpr uint8_t SDA_PIN = 4;
constexpr uint8_t SCL_PIN = 5;
constexpr uint8_t EEPROM_BASE_ADDRESS = 0x50;
constexpr uint16_t EEPROM_SIZE = 2048;
bool i2cReady = false;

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

void dumpEeprom() {
  if (!i2cReady) {
    Serial.println(F("ERROR: I2C initialization failed"));
    return;
  }

  static uint8_t data[EEPROM_SIZE];
  uint32_t crc = 0xFFFFFFFFUL;

  for (uint16_t address = 0; address < EEPROM_SIZE; ++address) {
    if (!readEepromByte(address, data[address])) {
      Serial.print(F("ERROR: EEPROM read failed at 0x"));
      Serial.println(address, HEX);
      return;
    }
    crc = crc32Update(crc, data[address]);
  }

  crc ^= 0xFFFFFFFFUL;
  Serial.println(F("DUMP_BEGIN"));
  Serial.write(data, sizeof(data));
  Serial.printf("DUMP_END:%08lX\n", static_cast<unsigned long>(crc));
}

}  // namespace

void setup() {
  Serial.begin(115200);
  i2cReady = Wire.begin(SDA_PIN, SCL_PIN);
  if (i2cReady) {
    Wire.setClock(100000);
    Serial.println(F("READY:M24C16_BACKUP_V1"));
  } else {
    Serial.println(F("ERROR: I2C initialization failed"));
  }
}

void loop() {
  if (Serial.available() == 0) {
    return;
  }

  const char command = static_cast<char>(Serial.read());
  if (command == '?') {
    Serial.println(F("READY:M24C16_BACKUP_V1"));
  } else if (command == 'D') {
    dumpEeprom();
  }
}

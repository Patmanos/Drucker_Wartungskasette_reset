#include <Wire.h>

namespace {

constexpr uint8_t SDA_PIN = 4;
constexpr uint8_t SCL_PIN = 5;
constexpr uint8_t EEPROM_BASE_ADDRESS = 0x50;
constexpr uint16_t EEPROM_SIZE = 2048;
constexpr uint8_t PAGE_SIZE = 16;
constexpr uint8_t SERIAL_CHUNK_SIZE = 32;
constexpr uint32_t EEPROM_WRITE_TIMEOUT_MS = 30;
constexpr uint32_t SERIAL_FRAME_TIMEOUT_MS = 10000;

bool i2cReady = false;

uint32_t crc32Update(uint32_t crc, uint8_t value) {
  crc ^= value;
  for (uint8_t bit = 0; bit < 8; ++bit) {
    crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320UL : 0);
  }
  return crc;
}

uint32_t crc32(const uint8_t *data, size_t length) {
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t index = 0; index < length; ++index) {
    crc = crc32Update(crc, data[index]);
  }
  return crc ^ 0xFFFFFFFFUL;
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

bool readEeprom(uint8_t *data) {
  for (uint16_t address = 0; address < EEPROM_SIZE; ++address) {
    if (!readEepromByte(address, data[address])) {
      Serial.printf("ERROR: EEPROM read failed at 0x%04X\n", address);
      return false;
    }
  }
  return true;
}

bool writePage(uint16_t address, const uint8_t *data) {
  const uint8_t deviceAddress =
      EEPROM_BASE_ADDRESS | static_cast<uint8_t>((address >> 8) & 0x07);

  Wire.beginTransmission(deviceAddress);
  Wire.write(static_cast<uint8_t>(address & 0xFF));
  Wire.write(data, PAGE_SIZE);
  if (Wire.endTransmission() != 0) {
    Serial.printf("ERROR: EEPROM page write failed at 0x%04X\n", address);
    return false;
  }

  const uint32_t start = millis();
  while (millis() - start < EEPROM_WRITE_TIMEOUT_MS) {
    Wire.beginTransmission(deviceAddress);
    if (Wire.endTransmission() == 0) {
      return true;
    }
    delay(1);
  }

  Serial.printf("ERROR: EEPROM write timeout at 0x%04X\n", address);
  return false;
}

bool readExact(uint8_t *destination, size_t length) {
  const size_t received = Serial.readBytes(destination, length);
  if (received == length) {
    return true;
  }
  Serial.printf("ERROR: incomplete serial frame (%u/%u bytes)\n",
                static_cast<unsigned>(received),
                static_cast<unsigned>(length));
  return false;
}

uint32_t readUint32Le(const uint8_t *data) {
  return static_cast<uint32_t>(data[0]) |
         (static_cast<uint32_t>(data[1]) << 8) |
         (static_cast<uint32_t>(data[2]) << 16) |
         (static_cast<uint32_t>(data[3]) << 24);
}

void restoreEeprom() {
  static uint8_t header[8];
  static uint8_t current[EEPROM_SIZE];
  static uint8_t verify[EEPROM_SIZE];
  static uint8_t target[EEPROM_SIZE];

  if (!i2cReady) {
    Serial.println(F("ERROR: I2C initialization failed"));
    return;
  }

  Serial.setTimeout(SERIAL_FRAME_TIMEOUT_MS);
  if (!readExact(header, sizeof(header))) {
    return;
  }

  const uint32_t expectedCurrentCrc = readUint32Le(header);
  const uint32_t expectedTargetCrc = readUint32Le(header + 4);

  if (!readEeprom(current)) {
    return;
  }

  const uint32_t currentCrc = crc32(current, EEPROM_SIZE);
  if (currentCrc != expectedCurrentCrc) {
    Serial.printf("ERROR: current EEPROM does not match backup (%08lX)\n",
                  static_cast<unsigned long>(currentCrc));
    return;
  }

  Serial.printf("PRECHECK_OK:%08lX\n",
                static_cast<unsigned long>(currentCrc));

  for (uint16_t offset = 0; offset < EEPROM_SIZE;
       offset += SERIAL_CHUNK_SIZE) {
    if (!readExact(target + offset, SERIAL_CHUNK_SIZE)) {
      return;
    }
    Serial.printf("CHUNK_OK:%04X\n", offset + SERIAL_CHUNK_SIZE);
  }

  const uint32_t targetCrc = crc32(target, EEPROM_SIZE);
  if (targetCrc != expectedTargetCrc) {
    Serial.printf("ERROR: target CRC mismatch (%08lX)\n",
                  static_cast<unsigned long>(targetCrc));
    return;
  }

  Serial.printf("IMAGE_OK:%08lX\n", static_cast<unsigned long>(targetCrc));
  Serial.println(F("WRITE_STARTED"));
  for (uint16_t address = 0; address < EEPROM_SIZE; address += PAGE_SIZE) {
    if (!writePage(address, target + address)) {
      return;
    }
  }

  if (!readEeprom(verify)) {
    return;
  }

  for (uint16_t address = 0; address < EEPROM_SIZE; ++address) {
    if (verify[address] != target[address]) {
      Serial.printf("ERROR: verify mismatch at 0x%04X\n", address);
      return;
    }
  }

  Serial.printf("WRITE_OK:%08lX\n",
                static_cast<unsigned long>(crc32(verify, EEPROM_SIZE)));
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(SERIAL_FRAME_TIMEOUT_MS);
  i2cReady = Wire.begin(SDA_PIN, SCL_PIN);
  if (i2cReady) {
    Wire.setClock(100000);
    Serial.println(F("READY:M24C16_WRITER_V1"));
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
    Serial.println(F("READY:M24C16_WRITER_V1"));
  } else if (command == 'W') {
    restoreEeprom();
  }
}

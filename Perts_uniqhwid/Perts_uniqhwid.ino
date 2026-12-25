#include <Arduino_UniqueHWId.h>

void setup() {
  Serial.begin(9600);
  while (!Serial) {}

  microId MicroId;
  networkId NetworkId;
  secureId SecureId;

  uint8_t idData[UniqueHWId::BOARD_PROVISIONING_ID_SIZE];
  uint8_t offset = 0;
  uint32_t size = sizeof(idData);

  if (!MicroId.get(&idData[offset], size - offset)) {
    Serial.println("MicroId.get returned false.");
  } else {
    Serial.println("MicroId.get returned true.");
  }

  if(NetworkId.begin()) {
    uint32_t size = sizeof(idData);
    offset += UC_UID_SIZE;
    if (!NetworkId.get(&idData[offset], size - offset)) {
      Serial.println("NetworkId.get returned false.");
    } else {
      Serial.println("NetworkId.get returned true.");
    }
  } else {
    Serial.println("NetworkId.begin returned false.");
  }

  if(SecureId.begin()) {
    offset += NETWORK_ID_SIZE;
    if (!SecureId.get(&idData[offset], size - offset)) {
      Serial.println("SecureId.get returned false.");
    } else {
      Serial.println("SecureId.get returned true.");
    }
  } else {
    Serial.println("SecureId.begin returned false.");
  }
}

void loop() {}

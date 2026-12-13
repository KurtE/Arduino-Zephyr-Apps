/*
    This file is part of the Arduino_HWUniqueId library.

    Copyright (c) 2024 Arduino SA

    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#include <zephyr/drivers/hwinfo.h>
#include <Arduino_UniqueHWId.h>
//#include <usb_descriptor.h>

void setup() {
  Serial.begin(9600);
  while (!Serial)
    ;

  UniqueHWId Id;
  if (Id.begin()) {
    Serial.println(Id.get());
  } else {
    Serial.println("cannot get board hardware unique Id");
  }
	Serial.print("From HWINFO: ");
  Serial.println(get_usb_update_sn_string_descriptor());
}

String get_usb_update_sn_string_descriptor(void) {
  uint8_t hwid[16];
  char sn[33];
  const char hex[] = "0123456789ABCDEF";
  int hwlen;
	int i = 0;

  hwlen = hwinfo_get_device_id(hwid, sizeof(hwid));
  if (hwlen > 0) {
    for (i = 0; i < hwlen; i++) {
      sn[i * 2] = hex[hwid[i] >> 4];
      sn[i * 2 + 1] = hex[hwid[i] & 0xF];
    }
  }
	sn[i*2] = '\0';
	return String(sn);
}


void loop() {
}

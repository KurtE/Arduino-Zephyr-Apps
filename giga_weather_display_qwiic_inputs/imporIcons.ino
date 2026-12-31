
// Helper to draw PNG files from SD card at (x, y) coordinates
void drawBMPImage(const char *filename, int x, int y) {
  const uint16_t *image = (const uint16_t *)filename;
#if defined(ARDUINO_GIGA) || defined(ARDUINO_PORTENTA_H7_M7)
  tft.drawRGBBitmap(x, y, image, 64, 64);
#else
  tft.writeRect(x, y, 64, 64, image);
#endif


}

void draw24x24ScaledImage(const char *filename, int x, int y) {
  const uint16_t *image = (const uint16_t *)filename;
#if defined(ARDUINO_GIGA) || defined(ARDUINO_PORTENTA_H7_M7)
  tft.drawRGBBitmap(x, y, image, 24, 24);
#else
  tft.writeRect(x, y, 24, 24, scaled_image);
#endif
}


void drawKeyboard(const char *filename, int x, int y) {
  const uint16_t *image = (const uint16_t *)filename;
  tft.drawRGBBitmap(x, y, image, 40, 14);
}
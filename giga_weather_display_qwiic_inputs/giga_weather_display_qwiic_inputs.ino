
//=============================================================================
// A Weather display app for the Arduino GIGA board and GIGA Display shield
// that runs on the Arduino Zephyr setup (Boards->Arduino Zephyr Boards)
// This sketch was developed to test out different features of the
// ArduinoCore-zephyr code base on the GIGA.
//
// Developed by: mjs513 and KurtE
//
// It uses the boards built in Wifi controller to communicate with the
// website open-meteo.com to request location, weather and air quality
// information, which is returned in a JSON format, which is displayed
// on the screen.
//
// This sketch stores, the Wifi-security information as well as
// site location into a JSON type file, that is stored in the
// /storage section of the Flash memory.  This may require you to run
// the Example: Storage->FlashFormat to both setup the storage area
// as well as preserve/install the Wifi information.
//
// Note: we have found some GIGAs appear to have issues at times
// connecting to the Wifi.  In those cases, we have found that if you
// turn it off and try again several minutes later it may work again.
//
// This sketch also uses the touch controller on the display.  If you
// click on the 5-day forecast area on a day, the display will be
// updated to show that day’s information, clicking the back button,
// returns you to the main screen.  If you click on the keyboard
// icon toward the upper right, it brings up a keyboard entry
// area which allows you to type in a new location, which can
// be any location known by open-meteo, including zip codes.
// Alternatively, you can also type in a new location using
// the serial monitor.
//
// The Keyboard code is a modified version of:
// https://github.com/KrisKasprzak/ILI9341_t3_Keypad
//
// Note: We have found at least two configurations of the GT911
// touch controller, and this code includes code to detect
// the two we know of and maps the touch point to the display
// points for the different orientations of the display.
//
// While doing this we have done similar programs on some different hardware
// specifically on Teensy 4.x boards using different Wifi Setups.
//     https://github.com/mjs513/Teensy-WiFi-Apps
//
// Thes different sketches are discussed on a few different forum threads:
// https://forum.arduino.cc/t/playing-with-zephyr-v1-0-0-on-giga-and-wifi/1458103
// https://forum.pjrc.com/index.php?threads/teensy-4-x-esp32-stack.78071/
// https://forum.pjrc.com/index.php?threads/call-to-arms-teensy-wifi-true.77099/
//
// Warning: There are no guarantees or warrantees with this sketch.
// Use it at your own risk or hopefully fun.
//=============================================================================

//============================================================================
// Includes for optional input devices.  You will need at least one
// if you wish to have any control over the sketch like keyboard...
//============================================================================
#include <SparkFun_Qwiic_Button.h>
#include <SparkFun_Qwiic_Keypad_Arduino_Library.h>  //Click here to get the library: http://librarymanager/All#SparkFun_keypad
#include <SparkFun_Qwiic_Joystick_Arduino_Library.h>

// For Modulino buttons and joystick support
#include <Arduino_Modulino.h>

// For Touch screen support.
#if defined(CONFIG_INPUT_GT911)
#include "Arduino_GigaDisplayTouch.h"
#endif
//=============================================================================
#define USE_KEYBOARD

#if defined(ARDUINO_PORTENTA_H7_M7)
#define PORTENTA_USE_GIGA_DISPLAY
#define USE_ETHERNET
#endif

#define USE_JSON_SECURITY_FILE


#include <SPI.h>

#include <ZephyrClient.h>
#include <zephyr/fs/fs.h>
#ifdef USE_ETHERNET
#include "ZephyrEthernet.h"
// Set the static IP address to use if the DHCP fails to assign
IPAddress ip(192, 168, 2, 177);
IPAddress myDns(192, 168, 2, 1);
#else
#include <WiFi.h>
int status = WL_IDLE_STATUS;
#endif

#include "Arduino_GigaDisplay_GFX.h"

/******************** GFX FONTS ***********************/
//#include <Fonts/FreeSans9pt7b.h>
//#include <Fonts/FreeSans12pt7b.h>
//#include <Fonts/FreeSans18pt7b.h>
//#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
//#include <Fonts/FreeSansBold18pt7b.h>
//Custom Fonts, https:/rop.nl/truetype2gfx/
#include "customFonts/FreeSansBold14pt7b.h"
//#include "customFonts/FreeSansBold20pt7b.h"
#include "customFonts/FreeSans14pt7b.h"
//#include "customFonts/FreeSans20pt7b.h"
//#include "customFonts/FreeSans16pt7b.h"
//#include "customFonts/FreeSansBold16pt7b.h"
#include "customFonts/FreeSans10pt7b.h"
#include "customFonts/FreeSansBold10pt7b.h"

//Touch library
#include "GFX_Keyboard.h"

#include <ArduinoJson.h>
#include "forwardDecs.h"

// Allocated document capacity
JsonDocument doc;

const char *server = "api.open-meteo.com";
const char *geocoding_api_server = "geocoding-api.open-meteo.com";
const char *air_quality_server = "air-quality-api.open-meteo.com";

const int port = 80;
constexpr uint32_t kDHCPTimeout = 15000;

/***********************************************************/

char g_wifi_ssid[80];
char g_wifi_password[80] = "";

int keyIndex = 0;  // your network key Index number (needed only for WEP)

ZephyrClient client;


String g_weather_city = "";
uint32_t g_weather_cycle_time_ms = (uint32_t)(15 * 60 * 1000);  // cycle time in MS 10 * 60 *1000;
uint32_t g_last_cycle_time_ms = 0;
String g_weather_time_zone = "";
double g_weather_latitude = 0;
double g_weather_longitude = 0;

//=============================================================================
//
// Experiment with Qwiic and Modulino controls for OTA and navigation on screen
//
//=============================================================================

#if __has_include(<Arduino_GigaDisplayTouch.h>)
#include "GigaMapTouch.h"
Arduino_GigaDisplayTouch ts;
#endif

#if __has_include(<SparkFun_Qwiic_Button.h>)
QwiicButton qbutton;
bool qbutton_found = false;
#endif

#if __has_include(<SparkFun_Qwiic_Keypad_Arduino_Library.h>)
KEYPAD qkeypad;  //Create instance of this object
bool qkeypad_found = false;
#endif

#if __has_include(<SparkFun_Qwiic_Joystick_Arduino_Library.h>)
JOYSTICK qjoystick;
bool qjoystick_found = false;
#endif

#if __has_include(<Arduino_Modulino.h>)
ModulinoButtons mbuttons;
bool mbuttons_found = false;

ModulinoJoystick mjoystick;
bool mjoystick_found = false;


#endif


enum {
  FONT_10,
  FONT_11,
  FONT_12,
  FONT_14,
  FONT_20,
  FONT_10_Bold,
  FONT_11_Bold,
  FONT_12_Bold,
  FONT_14_Bold,
  FONT_18_BOLD,
  FONT_20_BOLD
};

#if defined(ARDUINO_PORTENTA_H7_M7) && !defined(PORTENTA_USE_GIGA_DISPLAY)
ArduinoUSBCVideo_GFX tft;
#else
GigaDisplay_GFX tft;
#endif

Keyboard MyKeyboard(&tft);

#define FONT_BUTTON FreeSans14pt7b  //FreeSans18pt7b  // font for keypad buttons
uint16_t ScreenLeft = 9, ScreenRight = 790, ScreenTop = 15, ScreenBottom = 472;


/*************************************************/
//#define Serial_printf printk
#if defined(ARDUINO_PORTENTA_H7_M7) && !defined(PORTENTA_USE_GIGA_DISPLAY)
#define Serial_printf printk
#else
void Serial_printf(const char *format, ...) {
  char buffer[256];
  va_list ap;
  va_start(ap, format);
  int cb_ret = vsnprintf(buffer, sizeof(buffer), format, ap);
  Serial.write(buffer, cb_ret);
}
#endif

class SerialToprintk : public Print {
public:
  SerialToprintk()
    : cb_buffer(0) {}
  virtual size_t write(uint8_t c) {
    buffer[cb_buffer++] = c;
    if (cb_buffer >= (sizeof(buffer) - 1)) {
      buffer[sizeof(buffer) - 1] = 0;
      printk("%s", buffer);
      cb_buffer = 0;
    }
    return 1;
  }
  virtual int availableForWrite() {
    return 1000;
  }
  void flush() {
    if (cb_buffer && (cb_buffer < sizeof(buffer))) {
      buffer[cb_buffer] = 0;
      printk("%s", buffer);
      cb_buffer = 0;
    }
  }

  uint8_t buffer[80];
  uint8_t cb_buffer = 0;  // can only go to 255
};


void tft_printf(const char *format, ...) {
  char buffer[256];
  va_list ap;
  va_start(ap, format);
  int cb_ret = vsnprintf(buffer, sizeof(buffer), format, ap);
  tft.write(buffer, cb_ret);
}


const GFXfont *cur_gfx_font = nullptr;
inline void SetTFTFont(const GFXfont *f) {
  cur_gfx_font = f;
  tft.setFont(f);
}


/*************************************************/
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 4000) {}

  Wire.begin();  // warning will Fault the processor if we call qbutton.begin with wire without this call

  // Lets try to see if we have a sparkfun Q button.
#if __has_include(<SparkFun_Qwiic_Button.h>)
  Serial_printf("Call qbutton.begin()\n");
  qbutton_found = qbutton.begin(SFE_QWIIC_BUTTON_DEFAULT_ADDRESS, Wire);
  Serial_printf("QButton begin: %u\n", qbutton_found);
  if (qbutton_found) qbutton.LEDon(64);
#endif
// and keypad while we are at it...
#if __has_include(<SparkFun_Qwiic_Keypad_Arduino_Library.h>)
  qkeypad_found = qkeypad.begin();
  Serial_printf("Qkeypad begin: %u\n", qkeypad_found);
  if (qkeypad_found) MyKeyboard.registerQwiicKeypad(&qkeypad);
#endif

    // and joystick...
#if __has_include(<SparkFun_Qwiic_Joystick_Arduino_Library.h>)
  qjoystick_found = qjoystick.begin();
  Serial_printf("Qjoystick begin: %u\n", qjoystick_found);
  // sounds like first query always returns 0xffff...
  if (qjoystick_found) {
    qjoystick.getHorizontal();
    qjoystick.getVertical();
    MyKeyboard.registerQwiicJoystick(&qjoystick);
  }
#endif

  // and don't forget Modulino
#if __has_include(<Arduino_Modulino.h>)
  Modulino.begin();
  // Detect and connect to buttons module
  mbuttons_found = mbuttons.begin();
  Serial_printf("MButtons begin: %u\n", mbuttons_found);
  if (mbuttons_found) MyKeyboard.registerModulinoButtons(&mbuttons);

  mjoystick_found = mjoystick.begin();
  Serial_printf("MJoystick begin: %u\n", mjoystick_found);
  if (mjoystick_found) MyKeyboard.registerModulinoJoystick(&mjoystick);

#endif

  tft.begin();
#if defined(ARDUINO_PORTENTA_H7_M7) && !defined(PORTENTA_USE_GIGA_DISPLAY)
  tft.setRotation(0);  // Landscape (1024x768)
#else
  tft.setRotation(1);  // Landscape (800, 490)
#endif

  tft.fillScreen(COLOR_BG);
  SetTFTFont(&FreeSans10pt7b);

  drawWeatherDashboard();
  printk("after call: drawWeatherDashboard\n");

#ifdef USE_JSON_SECURITY_FILE
  read_or_initialize_json_security_file();
  printk("after call: read_or_initialize_json_security_file\n");
#endif
#ifdef USE_ETHERNET
  while (Ethernet.linkStatus() != LinkON) {
    Serial_printf("Waiting for link on\n");
    delay(100);
  }

  // start the Ethernet connection:
  Serial_printf("Initialize Ethernet with DHCP:\n");
  if (Ethernet.begin() == 0) {
    Serial_printf("Failed to configure Ethernet using DHCP\n");
    // Check for Ethernet hardware present
    if (Ethernet.hardwareStatus() == EthernetNoHardware) {
      Serial_printf("Ethernet shield was not found.  Sorry, can't run without hardware. :(\n");
      while (true) {
        delay(1);  // do nothing, no point running without Ethernet hardware
      }
    }
    if (Ethernet.linkStatus() == LinkOFF) {
      Serial_printf("Ethernet cable is not connected.\n");
    }
    // try to congifure using IP address instead of DHCP:
    Ethernet.begin(ip, myDns);
  } else {
    Serial_printf("  DHCP assigned IP %s\n", Ethernet.localIP().toString().c_str());
  }

  IPAddress ip = Ethernet.dnsServerIP();
  Serial.print("DNS Server IP Address:n");
  Serial.println(ip.toString().c_str());

#else
  Serial_printf("Network: %s\n", g_wifi_ssid);

  if (strlen(g_wifi_password) == 0) {
    Serial_printf("Enter WiFi network Password:\n");
    Serial.setTimeout(10000);
    String password_string = Serial.readString();
    password_string.trim();
    password_string.toCharArray(g_wifi_password, password_string.length() + 1);
    Serial_printf("<%s>\n", g_wifi_password);
  }
  // check for the WiFi module:
  if (WiFi.status() == WL_NO_SHIELD) {
    Serial_printf("Communication with WiFi module failed!\n");
    // don't continue
    while (true)
      ;
  }

  // attempt to connect to Wifi network:
  uint32_t time_before_wifi_begin = millis();
  while (true) {
    Serial_printf("Attempting to connect to WiFi: %s\n", g_wifi_ssid);
    // Connect to WPA/WPA2 network. Change this line if using open or WEP network:
    status = WiFi.begin(g_wifi_ssid, g_wifi_password);
    // wait 3 seconds for connection:
    if (status == WL_CONNECTED) break;
    delay(3000);
  }
  // print your board's IP address:
  Serial_printf("Time elapsed in WiFi.begin loop in ms: %u\n", (uint32_t)(millis() - time_before_wifi_begin));
  IPAddress ip = WiFi.localIP();
  Serial_printf("IP Address: %s\n", ip.toString().c_str());
  printWifiStatus();

#endif
  if (g_weather_city.equals("")) {
    g_weather_city = "Disneyland";
    g_weather_time_zone = "";
  }
  appState = (g_weather_time_zone.length() == 0) ? FETCH_MAP_CITY_TO_LOCATION : FETCH_CURRENT;

#if __has_include(<Arduino_GigaDisplayTouch.h>)
  if (ts.begin()) {
    Serial_printf("Touch controller init - OK\n");
  } else {
    Serial_printf("Touch controller init - FAILED\n");
    while (1)
      ;
  }

  // Initialize the touch screen mapping...
  GigaDisplayTouchMap::setScreeninfo(1, tft.width(), tft.height());
  MyKeyboard.registerTouchCB(&mykeyboard_touch_cb);
#endif

  MyKeyboard.init(COLOR_BLACK, COLOR_WHITE, COLOR_BLUE, COLOR_DARKGREY, COLOR_DARKGREY, COLOR_NAVY, COLOR_BLACK, &FONT_BUTTON);
  // optional methods
  // max input characters is controlled by in the .h file
  // #define MAX_KEYBOARD_CHARS 18
  // change input display color
  MyKeyboard.setDisplayColor(COLOR_WHITE, COLOR_BLUE);
}

#if __has_include(<Arduino_GigaDisplayTouch.h>)
bool mykeyboard_touch_cb(int &x, int &y) {
  uint8_t contacts;
  GDTpoint_t points[5];

  extern Arduino_GigaDisplayTouch ts;
  contacts = ts.getTouchPoints(points);

  if (contacts > 0) {
    GigaDisplayTouchMap::mapTouchPoint(points[0].x, points[0].y, x, y);
    return true;
  }

  return false;
}
#endif

#ifndef USE_ETHERNET
void printWifiStatus() {
  // print the SSID of the network you're attached to:
  Serial_printf("SSID: %s\n", WiFi.SSID());

  // print your board's IP address:
  IPAddress ip = WiFi.localIP();
  Serial_printf("IP Address: %s\n", ip.toString().c_str());

  IPAddress ip_gateway = WiFi.gatewayIP();
  Serial_printf("Gateway IP Address: %s\n", ip_gateway.toString().c_str());

  //ip = WiFi.dnsServerIP();
  //Serial_printf("DNS Server IP Address: %s\n", ip.toString().c_str());
  // try to set dns to gateway...
  //WiFi.setDnsServerIP(ip_gateway);
  //ip = WiFi.dnsServerIP();
  //Serial_printf("changed DNS Server IP Address: %s\n", ip.toString().c_str());



  // print the received signal strength:
  long rssi = WiFi.RSSI();
  Serial_printf("signal strength (RSSI): %ld dBm\n", rssi);
}
#endif


//=============================================================================
// Main Loop
//=============================================================================
void loop() {

  // First check and process any input devices
  check_and_process_input_devices();

  switch (appState) {
    case FETCH_MAP_CITY_TO_LOCATION:
      Serial_printf("\n[0/3] Map City to Location...\n");
      if (sendMapCityRequest()) {
        appState = READ_MAP_CITY_TO_LOCATION;
      } else {
        Serial_printf("Connection failed.\n");
        appState = DONE_APP;
      }
      break;
    case READ_MAP_CITY_TO_LOCATION:
      if (processIncomingStream(printMapCityData)) {
        appState = FETCH_CURRENT;
        // Save away the data
        write_json_security_and_location_file();
      }
      break;

    case FETCH_CURRENT:
      Serial_printf("\n[1/5] Requesting Current Weather...\n");
      if (sendCurrentRequest()) {
        appState = READ_CURRENT;
      } else {
        Serial_printf("Connection failed.\n");
        appState = DONE_APP;
      }
      break;

    case READ_CURRENT:
      if (processIncomingStream(printCurrentData)) {
        appState = FETCH_HOURLY;
      }
      break;

    case FETCH_HOURLY:
      Serial_printf("\n[2/5] Requesting Hourly Forecast...\n");
      if (sendHourlyRequest()) {
        appState = READ_HOURLY;
      } else {
        Serial_printf("Connection failed.\n");
        appState = DONE_APP;
      }
      break;

    case READ_HOURLY:
      if (processIncomingStream(printHourlyData)) {
        appState = FETCH_DAILY;
      }
      break;

    case FETCH_DAILY:
      Serial_printf("\n[3/3] Requesting Daily Forecast...\n");
      if (sendDailyRequest()) {
        appState = READ_DAILY;
      } else {
        Serial_printf("Connection failed.\n");
        appState = DONE_APP;
      }
      break;

    case READ_DAILY:
      if (processIncomingStream(printDailyData)) {
        appState = FETCH_AIR_QUALITY;
      }
      break;

    case FETCH_AIR_QUALITY:
      Serial.println("\n[5/5] Requesting Air Quality...");
      if (sendAirQualityRequest()) {
        appState = READ_AIR_QUALITY;
      } else {
        Serial_printf("Connection failed.\n");
        appState = DONE_APP;
      }
      break;

    case READ_AIR_QUALITY:
      if (processIncomingStream(printAirQualityData)) {
        showMainDashboard();

        Serial_printf("All data successfully fetched!\n");
        Serial_printf("Enter City name:\n");
        appState = DONE_APP;
        g_last_cycle_time_ms = millis();
      }
      break;
    case DONE_APP:
      break;

    default:
      break;
  }

#if __has_include(<Arduino_GigaDisplayTouch.h>)
  uint8_t contacts;
  GDTpoint_t points[5];

  contacts = ts.getTouchPoints(points);

  if (contacts > 0) {
    int touchX;
    int touchY;
    GigaDisplayTouchMap::mapTouchPoint(points[0].x, points[0].y, touchX, touchY);
    //int touchX = points[0].x;
    //int touchY = points[0].y;

    // STATE 1: Processing touches on the Main Dashboard
    if (currentScreen == SCREEN_MAIN) {
      int selectedDay = getTouchedForecastCard(touchX, touchY);
      if (selectedDay != -1) {
        Serial_printf("Opening Detail View for Day %d\n", selectedDay);
        showDayDetailScreen(selectedDay);
        delay(300);  // Debounce touch
      }
#if defined(USE_KEYBOARD)
      if (isKeyboardClicked(touchX, touchY)) {
        // Make sure touch is released before we go to the keyboard
        while ((contacts = ts.getTouchPoints(points)) > 0) {}


        if (showKeyboard()) {
          return;  // new city typed in.
        }
      }
#endif
    }

    // STATE 2: Processing touches on the Detail Screen
    else if (currentScreen == SCREEN_DETAIL) {
      if (isBackButtonClicked(touchX, touchY)) {
        Serial.println("Back Button Pressed! Returning to Main Dashboard...");
        showMainDashboard();
        delay(300);  // Debounce touch
      }
    } else if (currentScreen == SCREEN_KEYBOARD) {
      if (isBackButtonClicked(touchX, touchY)) {
        //Serial.println("Back Button Pressed! Returning to Main Dashboard...");
        showMainDashboard();
        delay(50);  // Debounce touch
      }
    }
  }
#endif

  if (Serial.available()) {
    g_weather_city = Serial.readString();
    g_weather_city.trim();
    g_weather_city.replace(' ', '+');
    Serial_printf("New City: %s\n", g_weather_city.c_str());
    appState = FETCH_MAP_CITY_TO_LOCATION;
  }

  // see if we timed out and should start a new read cycle
  uint32_t delta_time = millis() - g_last_cycle_time_ms;
  if (g_weather_cycle_time_ms < (5 * 60 * 1000)) g_weather_cycle_time_ms = 5 * 60 * 1000;
  if (delta_time > g_weather_cycle_time_ms) {
    Serial_printf("\n*** Start new read cycle ***\n");
    appState = (g_weather_time_zone.length() == 0) ? FETCH_MAP_CITY_TO_LOCATION : FETCH_CURRENT;
    g_last_cycle_time_ms = millis();  // don't keep hitting this
  }
}

//=============================================================================
// Check and process any buttons and other input devices
//=============================================================================
void check_and_process_input_devices() {
#if __has_include(<SparkFun_Qwiic_Button.h>)
  if (qbutton_found) {
    if (qbutton.hasBeenClicked()) {
      qbutton.clearEventBits();
      try_ota_update();
    }
  }
#endif

#if __has_include(<Arduino_Modulino.h>)
  if (mbuttons_found) {
    if (mbuttons.update()) {
      // use mbutton 0 as action button.
      if (mbuttons.justPressed(0)) {
        if (mbuttons.isPressed(2) && mbuttons.isPressed(1)) {
          try_ota_update();
        } else {
          switch (selRegion) {
            case SEL_CURRENT:
              showMainDashboard();
              break;
            case SEL_DAY1:
            case SEL_DAY2:
            case SEL_DAY3:
            case SEL_DAY4:
            case SEL_DAY5:
              showDayDetailScreen((int)(selRegion - SEL_DAY1));
              selRegion = SEL_CURRENT;
              break;
            case SEL_KEYBOARD:
              showKeyboard();
              break;
            default:
              break;
          }
        }
      } else if (mbuttons.justPressed(1)) {
        SelectedRegion sel_new = (selRegion == SEL_LAST) ? SEL_CURRENT : (SelectedRegion)((int)selRegion + 1);
        setSelectedRegion(sel_new);
      }
    }
  }

  if (mjoystick_found) {
    static uint32_t last_joystick_change_ms;
    static uint8_t prev_button_pressed = 0;
    const static uint16_t JOYSTICK_REPEAT_TIME_MS = 500;

    // See if button was just pressed:
    mjoystick.update();
    bool button_pressed = mjoystick.isPressed();
    if (button_pressed && !prev_button_pressed) {
      //printk("mbutton just pressed: %d\n", selRegion);
      switch (selRegion) {
        case SEL_CURRENT:
          showMainDashboard();
          break;
        case SEL_DAY1:
        case SEL_DAY2:
        case SEL_DAY3:
        case SEL_DAY4:
        case SEL_DAY5:
          showDayDetailScreen((int)(selRegion - SEL_DAY1));
          selRegion = SEL_CURRENT;
          break;
        case SEL_KEYBOARD:
          showKeyboard();
          break;
        default:
          break;
      }
    }
    prev_button_pressed = button_pressed;

    if ((millis() - last_joystick_change_ms) > JOYSTICK_REPEAT_TIME_MS) {
      int8_t x = mjoystick.getX();
      int8_t y = mjoystick.getY();
      //if (x || y) printk("%d, %d\n", x, y);
      SelectedRegion sel_new;
      if (x <= -64) {
        if (selRegion <= SEL_CURRENT) sel_new = SEL_KEYBOARD;
        else sel_new = (SelectedRegion)((int)selRegion - 1);
        setSelectedRegion(sel_new);
        last_joystick_change_ms = millis();

      } else if (x >= 64) {
        if (selRegion >= SEL_LAST) sel_new = SEL_CURRENT;
        else sel_new = (SelectedRegion)((int)selRegion + 1);
        setSelectedRegion(sel_new);
        last_joystick_change_ms = millis();
      }

      if (y <= -64) {
        if (selRegion <= SEL_CURRENT) sel_new = SEL_KEYBOARD;
        else sel_new = (SelectedRegion)((int)selRegion - 1);
        setSelectedRegion(sel_new);
        last_joystick_change_ms = millis();
      } else if (y >= 64) {
        if (selRegion == SEL_LAST) sel_new = SEL_CURRENT;
        else sel_new = (SelectedRegion)((int)selRegion + 1);
        last_joystick_change_ms = millis();
      }
    }
  }

#endif

#if __has_include(<SparkFun_Qwiic_Joystick_Arduino_Library.h>)
  if (qjoystick_found) {
    static uint32_t last_joystick_change_ms;
    static uint8_t prev_button_pressed = 0;
    const static uint16_t JOYSTICK_REPEAT_TIME_MS = 500;

    // See if button was just pressed:
    bool button_pressed = qjoystick.getButton();
    if (button_pressed && !prev_button_pressed) {
      switch (selRegion) {
        case SEL_CURRENT:
          showMainDashboard();
          break;
        case SEL_DAY1:
        case SEL_DAY2:
        case SEL_DAY3:
        case SEL_DAY4:
        case SEL_DAY5:
          showDayDetailScreen((int)(selRegion - SEL_DAY1));
          selRegion = SEL_CURRENT;
          break;
        case SEL_KEYBOARD:
          showKeyboard();
          break;
        default:
          break;
      }
    }
    prev_button_pressed = button_pressed;

    if ((millis() - last_joystick_change_ms) > JOYSTICK_REPEAT_TIME_MS) {
      uint16_t x = qjoystick.getHorizontal();
      uint16_t y = qjoystick.getVertical();
      SelectedRegion sel_new;
      if (x <= 256) {
        if (selRegion <= SEL_CURRENT) sel_new = SEL_KEYBOARD;
        else sel_new = (SelectedRegion)((int)selRegion - 1);
        setSelectedRegion(sel_new);
        last_joystick_change_ms = millis();

      } else if (x >= 768) {
        if (selRegion == SEL_LAST) sel_new = SEL_CURRENT;
        else sel_new = (SelectedRegion)((int)selRegion + 1);
        setSelectedRegion(sel_new);
        last_joystick_change_ms = millis();
      }

      if (y <= 256) {
        if (selRegion == SEL_CURRENT) sel_new = SEL_KEYBOARD;
        else sel_new = (SelectedRegion)((int)selRegion - 1);
        setSelectedRegion(sel_new);
        last_joystick_change_ms = millis();
      } else if (y >= 768) {
        if (selRegion == SEL_KEYBOARD) sel_new = SEL_CURRENT;
        else sel_new = (SelectedRegion)((int)selRegion + 1);
        last_joystick_change_ms = millis();
      }
    }
  }
#endif

#if __has_include(<SparkFun_Qwiic_Keypad_Arduino_Library.h>)
  if (qkeypad_found) {
    qkeypad.updateFIFO();  // necessary for keypad to pull button from stack to readable register
    char button = qkeypad.getButton();
    switch (button) {
      case '*':
        showKeyboard();
        break;
      case '0':
        showMainDashboard();
        break;

      case '1':
      case '2':
      case '3':
      case '4':
      case '5':
        showDayDetailScreen(button - '1');
        break;
    }
  }
#endif
}

//=============================================================================
// Try to udatee the program
//=============================================================================
void try_ota_update() {
  tft.fillScreen(COLOR_BG);
  SetTFTFont(&FreeSans10pt7b);
  tft.setTextColor(COLOR_YELLOW);
  tft.setCursor(20, 20);
  tft.println("Try OTA");

#if defined(ARDUINO_PORTENTA_H7_M7) && !defined(PORTENTA_USE_GIGA_DISPLAY)
  if (!TryOTAUpdate(client, __FILE__, &tft, false)) {
#else
  if (!TryOTAUpdate(client, __FILE__, &Serial, false)) {
#endif
    delay(1000);
    tft.fillScreen(COLOR_BG);
    showMainDashboard();
  }
}

//=============================================================================
// Returns card index (0 to 4) if pressed, or -1 if touch is outside cards
//=============================================================================
int getTouchedForecastCard(int touchX, int touchY) {
  int colWidth = 140;
  int startX = 20;
  int spacing = 15;
  int cardY = 310;
  int cardH = 155;

  // Loop through all 5 cards and check bounding boxes
  for (int i = 0; i < 5; i++) {
    int cardX = startX + (i * (colWidth + spacing));

    if (touchX >= cardX && touchX <= (cardX + colWidth) && touchY >= cardY && touchY <= (cardY + cardH)) {
      return i;  // Touched card index
    }
  }

  return -1;  // No forecast card touched
}
bool isBackButtonClicked(int touchX, int touchY) {
  //tft.fillRoundRect(600, 15, 180, 40, 10, COLOR_WHITE);

  // Matches full-width bottom bar: fillRoundRect(20, 410, 760, 55, 10, COLOR_WHITE)
  int btnX = 600; //20;
  int btnY = 10; //410;
  int btnW = 200;
  int btnH = 55;

  return (touchX >= btnX && touchX <= (btnX + btnW) && touchY >= btnY && touchY <= (btnY + btnH));
}

#if defined(USE_KEYBOARD)
bool isKeyboardClicked(int touchX, int touchY) {
  //Serial.print(touchX); Serial.print(", "); Serial.println(touchY);

  int btnX = 700;
  int btnY = 0;
  int btnW = 100;
  int btnH = 28;

  return (touchX >= btnX && touchX <= (btnX + btnW) && touchY >= btnY && touchY <= (btnY + btnH));
}
#endif  //end keyboard

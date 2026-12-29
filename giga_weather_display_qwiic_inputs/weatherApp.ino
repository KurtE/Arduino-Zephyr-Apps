#define DAY_COUNT 5
#define HOUR_COUNT (DAY_COUNT * 24)
struct WeatherData {
  // Header / Current
  String location = "Loading...";
  String currentTime = "--/--/---- --:--";
  String conditionText = "--";
  int currentWmoCode = 0;
  float currentTemp = 0.0;

  // Right side metrics
  String sunrise = "--:--";
  String sunset = "--:--";
  int humidity = 0;
  float windSpeed = 0.0;
  int windDirection = 0;
  float pressure = 0.0;
  float rain = 0.0;
  float snow = 0.0;
  float precip = 0.0;
  int AQI = 0;
  float PM25 = 0.0;
  float PM10 = 0.0;

  // Multi-Day Forecast Storage
  String days[DAY_COUNT];
  String dates[DAY_COUNT];
  float tempsHigh[DAY_COUNT];
  float tempsLow[DAY_COUNT];
  uint8_t wmoCodes[DAY_COUNT];
  int pop[DAY_COUNT];          // Precipitation Probability (%)
  float precipSum[DAY_COUNT];  // Total Precip (in)
  float rainSum[DAY_COUNT];    // Rain (in)
  float snowSum[DAY_COUNT];    // Snow (in)
  float windMax[DAY_COUNT];    // Max Wind (mph)
  float gustsMax[DAY_COUNT];   // Max Gusts (mph)
  float cloudCover[DAY_COUNT];

  // Expanded Daily Array Fields
  String dailySunrise[DAY_COUNT];
  String dailySunset[DAY_COUNT];
  int dailyHumidity[DAY_COUNT];

  // Hourly data.
  float hourly_temps[HOUR_COUNT];
  uint8_t hourly_wmoCodes[HOUR_COUNT];
  int hourly_pop[HOUR_COUNT];          // Precipitation Probability (%)
  float hourly_rain[HOUR_COUNT];    // Rain (in)
  float hourly_snow[HOUR_COUNT];    // Snow (in)
  float hourly_wind[HOUR_COUNT];    // Max Wind (mph)
  float hourly_gust[HOUR_COUNT];   // Max Gusts (mph)
  float hourly_direction[HOUR_COUNT];   // Max Gusts (mph)
  float hourly_pressure[HOUR_COUNT];

} weather;

// Header detection state machine across loop iterations
uint8_t headerState = 0;
bool headerComplete = false;

// Helper to construct exact URL query
String buildQueryString(const char* basePath, JsonDocument& params) {
  String query = String(basePath);
  bool first = true;

  JsonObject obj = params.as<JsonObject>();
  for (JsonPair kv : obj) {
    query += first ? '?' : '&';
    first = false;

    query += kv.key().c_str();
    query += '=';

    if (kv.value().is<JsonArray>()) {
      bool firstElement = true;
      for (JsonVariant val : kv.value().as<JsonArray>()) {
        if (!firstElement) query += ',';
        query += val.as<String>();
        firstElement = false;
      }
    } else {
      query += kv.value().as<String>();
    }
  }
  return query;
}

// refine open-meteo wmo code 3 grouping of 1,2,3 into single code
int refineWMOCode(int originalCode, float cloudCoverMean, float popMax) {
  UNUSED(popMax);
  // Only refine dry non-precipitating codes (0 to 3)
  if (originalCode > 3) {
    return originalCode;  // Keep rain, snow, fog, thunderstorm codes intact
  }

  // Override logic based on mean daily cloud cover percentage
  if (cloudCoverMean < 10.0f) {
    return 0;  // Clear sky
  } else if (cloudCoverMean >= 10.0f && cloudCoverMean < 35.0f) {
    return 1;  // Mainly clear
  } else if (cloudCoverMean >= 35.0f && cloudCoverMean < 70.0f) {
    return 2;  // Partly cloudy
  } else {
    // If cloud cover is high, but PoP is very low, ensure it stays as Overcast (3)
    // rather than escalating to a rain/drizzle code.
    return 3;  // Overcast
  }
}

String getDayOfWeek(String dateStr) {
  // Expected input format: "YYYY-MM-DD" or "MM-DD"
  if (dateStr.length() < 10) return "Day";

  int year = dateStr.substring(0, 4).toInt();
  int month = dateStr.substring(5, 7).toInt();
  int day = dateStr.substring(8, 10).toInt();

  // Zeller's Congruence algorithm for day-of-week calculation
  if (month < 3) {
    month += 12;
    year--;
  }

  int k = year % 100;
  int j = year / 100;
  int h = (day + 13 * (month + 1) / 5 + k + k / 4 + j / 4 + 5 * j) % 7;

  // Zeller's result mapping (0 = Saturday, 1 = Sunday, etc.)
  const char* dayNames[] = { "Sat", "Sun", "Mon", "Tue", "Wed", "Thu", "Fri" };
  return String(dayNames[h]);
}

// Convert Open-Meteo weather codes to human-readable strings
const char* getWeatherDescription(int code) {
  switch (code) {
    case 0: return "Clear sky";
    case 1: return "Mainly clear";
    case 2: return "Partly cloudy";
    case 3: return "Overcast";
    case 45: return "Fog";
    case 48: return "Depositing rime fog";
    case 51: return "Light drizzle";
    case 53: return "Moderate drizzle";
    case 55: return "Dense drizzle";
    case 61: return "Slight rain";
    case 63: return "Moderate rain";
    case 65: return "Heavy rain";
    case 71: return "Slight snow";
    case 73: return "Moderate snow";
    case 75: return "Heavy snow";
    case 80: return "Slight rain showers";
    case 81: return "Moderate rain showers";
    case 82: return "Violent rain showers";
    case 95: return "Thunderstorm";
    default: return "Unknown";
  }
}

// -------------------------------------------------------------------
// Request Builders
// -------------------------------------------------------------------
bool sendMapCityRequest() {
  client.stop();  // Clear existing socket
  if (!client.connect(geocoding_api_server, port)) return false;

  JsonDocument params;
  params["name"] = g_weather_city;
  params["count"] = 1;

  String resource = buildQueryString("/v1/search", params);
  Serial_printf("Name Query:");
  Serial_printf("%s\n", resource.c_str());

  client.print("GET ");
  client.print(resource.c_str());
  //client.print(" HTTP/1.0\r\nHost: geocoding-api.open-meteo.com\r\nUser-Agent: Teensy-QNEthernet\r\nConnection: close\r\n\r\n");
  client.print(" HTTP/1.0\r\nHost: geocoding-api.open-meteo.com\r\nConnection: close\r\n\r\n");
  headerState = 0;
  headerComplete = false;
  error_in_deserializeJson = false;
  return true;
}

bool sendCurrentRequest() {
  client.stop();  // Clear existing socket
  if (!client.connect(server, port)) return false;

  JsonDocument params;
  params["latitude"] = g_weather_latitude;
  params["longitude"] = g_weather_longitude;

  JsonArray current = params["current"].to<JsonArray>();
  current.add("temperature_2m");
  current.add("wind_speed_10m");
  current.add("wind_direction_10m");
  current.add("weather_code");
  current.add("surface_pressure");
  current.add("rain");
  current.add("snowfall");
  current.add("precipitation");

  params["timezone"] = g_weather_time_zone;
  params["wind_speed_unit"] = "mph";
  params["temperature_unit"] = "fahrenheit";
  params["precipitation_unit"] = "inch";

  String resource = buildQueryString("/v1/forecast", params);

  client.print("GET ");
  client.print(resource.c_str());
  //client.print(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nUser-Agent: Teensy-QNEthernet\r\nConnection: close\r\n\r\n");
  client.print(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nConnection: close\r\n\r\n");

  headerState = 0;
  headerComplete = false;
  error_in_deserializeJson = false;
  return true;
}

bool sendHourlyRequest() {
  client.stop();  // Clear existing socket
  if (!client.connect(server, port)) return false;

  JsonDocument params;
  params["latitude"] = g_weather_latitude;
  params["longitude"] = g_weather_longitude;

  JsonArray hourly = params["hourly"].to<JsonArray>();
  hourly.add("temperature_2m");
  hourly.add("precipitation_probability");
  hourly.add("precipitation");
  hourly.add("rain");
  hourly.add("wind_speed_10m");
  hourly.add("wind_gusts_10m");
  hourly.add("wind_direction_10m");
  hourly.add("showers");
  hourly.add("snowfall");
  hourly.add("pressure_msl");
  hourly.add("weather_code");

  params["timezone"] = g_weather_time_zone;
  params["forecast_days"] = 5;
  params["wind_speed_unit"] = "mph";
  params["temperature_unit"] = "fahrenheit";
  params["precipitation_unit"] = "inch";
  //params["pressure_msl_unit"] = "inHg";

  String resource = buildQueryString("/v1/forecast", params);
  Serial.println(resource);

  client.print("GET ");
  client.print(resource.c_str());
  //client.print(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nUser-Agent: Teensy-QNEthernet\r\nConnection: close\r\n\r\n");
  client.print(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nConnection: close\r\n\r\n");

  headerState = 0;
  headerComplete = false;

  return true;
}


bool sendDailyRequest() {
  client.stop();  // Clear existing socket
  if (!client.connect(server, port)) return false;

  JsonDocument params;
  params["latitude"] = g_weather_latitude;
  params["longitude"] = g_weather_longitude;
  params["forecast_days"] = DAY_COUNT;
  JsonArray daily = params["daily"].to<JsonArray>();
  daily.add("temperature_2m_max");
  daily.add("temperature_2m_min");
  daily.add("snowfall_sum");
  daily.add("precipitation_probability_max");
  daily.add("weather_code");
  daily.add("wind_speed_10m_max");
  daily.add("wind_gusts_10m_max");
  daily.add("wind_direction_10m_dominant");
  daily.add("rain_sum");
  //daily.add("precipitation_sum");
  daily.add("sunrise");
  daily.add("sunset");
  daily.add("relative_humidity_2m_mean");
  daily.add("cloud_cover_mean");

  //params["timezone"] = "America/New_York";
  params["timezone"] = g_weather_time_zone;
  params["wind_speed_unit"] = "mph";
  params["temperature_unit"] = "fahrenheit";
  params["precipitation_unit"] = "inch";

  Serial.println("before BuildQueryString");
  Serial.flush();
  String resource = buildQueryString("/v1/forecast", params);
  Serial.println("After BuildQueryString");
  Serial.flush();

  client.print("GET ");
  client.print(resource.c_str());
  //client.print(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nUser-Agent: Teensy-QNEthernet\r\nConnection: close\r\n\r\n");
  client.print(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nConnection: close\r\n\r\n");
  headerState = 0;
  headerComplete = false;
  Serial.println("Exit sndDailyRequest");
  Serial.flush();
  return true;
}

bool sendDailyRequestSecondHalf() {
  Serial.println("Enter sndDailyRequestSecondHalf");
  Serial.flush();
  client.stop();  // Clear existing socket
  if (!client.connect(server, port)) return false;

  JsonDocument params;
  params["latitude"] = g_weather_latitude;
  params["longitude"] = g_weather_longitude;
  params["forecast_days"] = DAY_COUNT;
  JsonArray daily = params["daily"].to<JsonArray>();

  daily.add("wind_speed_10m_max");
  daily.add("wind_direction_10m_dominant");
  daily.add("sunrise");
  daily.add("sunset");
  daily.add("relative_humidity_2m_mean");

  //params["timezone"] = "America/New_York";
  params["timezone"] = g_weather_time_zone;
  params["wind_speed_unit"] = "mph";

  String resource = buildQueryString("/v1/forecast", params);

  client.print("GET ");
  client.print(resource.c_str());
  //client.print(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nUser-Agent: Teensy-QNEthernet\r\nConnection: close\r\n\r\n");
  client.print(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nConnection: close\r\n\r\n");
  headerState = 0;
  headerComplete = false;
  error_in_deserializeJson = false;
  return true;
}


bool sendAirQualityRequest() {
  //https://air-quality-api.open-meteo.com/v1/air-quality?latitude=48.5126&longitude=-122.61267&current=us_aqi,pm2_5,pm10&timezone=America%2FLos_Angeles&forecast_days=1
  client.stop();  // Clear existing socket
  if (!client.connect(air_quality_server, port)) return false;

  JsonDocument params;
  params["latitude"] = g_weather_latitude;
  params["longitude"] = g_weather_longitude;

  JsonArray current = params["current"].to<JsonArray>();
  current.add("us_aqi");
  current.add("pm2_5");
  current.add("pm10");

  params["timezone"] = g_weather_time_zone;

  String resource = buildQueryString("/v1/air-quality", params);

  client.print("GET ");
  client.print(resource.c_str());
  //  client.print(" HTTP/1.0\r\nHost: air-quality-api.open-meteo.com\r\nUser-Agent: Teensy-QNEthernet\r\nConnection: close\r\n\r\n");
  client.print(" HTTP/1.0\r\nHost: air-quality-api.open-meteo.com\r\nConnection: close\r\n\r\n");
  headerState = 0;
  headerComplete = false;
  error_in_deserializeJson = false;
  return true;
}

// -------------------------------------------------------------------
// Render Output Functions
// -------------------------------------------------------------------
void printMapCityData() {
  Serial_printf("\n====================== Map City ======================\n");

  // Lets remember this data for retrieving the weather data.
  const char* name = doc["results"][0]["name"];
  g_weather_latitude = doc["results"][0]["latitude"];
  g_weather_longitude = doc["results"][0]["longitude"];
  g_weather_time_zone = String(doc["results"][0]["timezone"]);

  Serial_printf("Name:                %s\n", name);
  Serial_printf("latitude:            %f\n", g_weather_latitude);
  Serial_printf("longitude:           %f\n", g_weather_longitude);
  Serial_printf("Time Zone:           %s\n", g_weather_time_zone.c_str());

  weather.location = String(name);
}

void printCurrentData() {
  Serial_printf("\n====================== CURRENT WEATHER ======================\n");
  Serial_printf("Time:                %s\n", doc["current"]["time"].as<const char*>());
  Serial_printf("Condition:           %s (Code %d)\n",
                getWeatherDescription(doc["current"]["weather_code"].as<int>()),
                doc["current"]["weather_code"].as<int>());
  Serial_printf("Temperature:         %.1f °F\n", doc["current"]["temperature_2m"].as<double>());
  Serial_printf("Pressure (MSL):      %.1f hPa\n", doc["current"]["pressure_msl"].as<double>());
  Serial_printf("Wind Speed:          %.1f mph\n", doc["current"]["wind_speed_10m"].as<double>());
  Serial_printf("Wind Direction:      %d°\n", doc["current"]["wind_direction_10m"].as<int>());
  Serial_printf("Rain:                %.2f in\n", doc["current"]["rain_sum"].as<double>());
  Serial_printf("Snowfall:            %.2f in\n", doc["current"]["snowfall_sum"].as<double>());

  weather.currentTime = String(doc["current"]["time"].as<const char*>());
  weather.currentWmoCode = doc["current"]["weather_code"].as<int>();
  weather.conditionText = String(getWeatherDescription(weather.currentWmoCode));
  weather.currentTemp = doc["current"]["temperature_2m"].as<double>();
  weather.pressure = doc["current"]["surface_pressure"].as<double>();
  weather.windSpeed = doc["current"]["wind_speed_10m"].as<double>();
  weather.windDirection = doc["current"]["wind_direction_10m"].as<int>();
  weather.rain = doc["current"]["rain_sum"].as<double>();
  weather.snow = doc["current"]["snowfall_sum"].as<double>();
  weather.precip = doc["current"]["precipitation_sum"].as<double>();
}

void printHourlyData() {
  JsonArray hourlyTime = doc["hourly"]["time"].as<JsonArray>();
  JsonArray hourlyTemp = doc["hourly"]["temperature_2m"].as<JsonArray>();
  JsonArray hourlyProb = doc["hourly"]["precipitation_probability"].as<JsonArray>();
  JsonArray hourlyPrecip = doc["hourly"]["precipitation"].as<JsonArray>();
  JsonArray hourlyRain = doc["hourly"]["rain"].as<JsonArray>();
  JsonArray hourlySnow = doc["hourly"]["snowfall"].as<JsonArray>();
  JsonArray hourlyPress = doc["hourly"]["pressure_msl"].as<JsonArray>();
  JsonArray hourlyWind = doc["hourly"]["wind_speed_10m"].as<JsonArray>();
  JsonArray hourlyWindGusts = doc["hourly"]["wind_gusts_10m"].as<JsonArray>();
  JsonArray hourlyWindDirection = doc["hourly"]["wind_direction_10m"].as<JsonArray>();
  JsonArray hourlyCode = doc["hourly"]["weather_code"].as<JsonArray>();

  // 1. SERIAL LOGGING TABLE
  size_t hoursToPrint = hourlyTime.size();  //min(hourlyTime.size(), (size_t)24);
  if (hourlyTime.size() > 0) {
    Serial.println("\n==================================================== HOURLY FORECAST ==================================================");
    Serial.println("   Time       Temp     Code   PoP%    Precipitation     Rain          Snow       Pressure     Wind     Gusts  Direction");
    Serial.println("------------------------------------------------------------------------------------------------------------------------");

    for (size_t i = 0; i < hoursToPrint; i++) {
      const char* fullTime = hourlyTime[i];
      const char* timeOnly = (strlen(fullTime) >= 16) ? (fullTime + 11) : fullTime;
      if (((i % 24) == 0) && (strlen(fullTime) >= 16)) {
        Serial_printf("  %.10s:\n", fullTime);
      }
      Serial_printf("   %-8s  %4.1f °F     %1d  %3d%%       %5.2f in      %5.2f in      %5.2f in      %4.1f    %4.1f mph  %4.1f mph   %2.1f\n",
                    timeOnly,
                    hourlyTemp[i].as<double>(),
                    hourlyCode[i].as<int>(),
                    hourlyProb[i].as<int>(),
                    hourlyPrecip[i].as<double>(),
                    hourlyRain[i].as<double>(),
                    hourlySnow[i].as<double>(),
                    hourlyPress[i].as<double>(),
                    hourlyWind[i].as<double>(),
                    hourlyWindGusts[i].as<double>(),
                    hourlyWindDirection[i].as<double>());
    }
  }

  // 2. STORE INTO STRUCT
  for (size_t i = 0; i < hoursToPrint; i++) {
    weather.hourly_temps[i] = hourlyTemp[i].as<float>();
    weather.hourly_wmoCodes[i] = hourlyCode[i].as<int>();
    weather.hourly_pop[i] = hourlyProb[i].as<int>();         // Precipitation Probability (%)
    weather.hourly_rain[i] = hourlyRain[i].as<float>();    // Rain (in)
    weather.hourly_snow[i] = hourlySnow[i].as<float>();    // Snow (in)
    weather.hourly_wind[i] = hourlyWind[i].as<float>();    // Max Wind (mph)
    weather.hourly_gust[i] = hourlyWindGusts[i].as<float>();   // Max Gusts (mph)
    weather.hourly_direction[i] = hourlyWindDirection[i].as<float>();   // Max Gusts (mph)
    weather.hourly_pressure[i] = hourlyPress[i].as<float>();
  }

}

void printDailyData() {
  JsonArray dailyTime = doc["daily"]["time"].as<JsonArray>();
  JsonArray dailyMax = doc["daily"]["temperature_2m_max"].as<JsonArray>();
  JsonArray dailyMin = doc["daily"]["temperature_2m_min"].as<JsonArray>();
  JsonArray dailyPop = doc["daily"]["precipitation_probability_max"].as<JsonArray>();
  JsonArray dailyPrecip = doc["daily"]["precipitation_sum"].as<JsonArray>();
  JsonArray dailyRain = doc["daily"]["rain_sum"].as<JsonArray>();
  JsonArray dailySnow = doc["daily"]["snowfall_sum"].as<JsonArray>();
  JsonArray dailyWind = doc["daily"]["wind_speed_10m_max"].as<JsonArray>();
  JsonArray dailyGusts = doc["daily"]["wind_gusts_10m_max"].as<JsonArray>();
  JsonArray dailyCode = doc["daily"]["weather_code"].as<JsonArray>();
  JsonArray sunrise = doc["daily"]["sunrise"].as<JsonArray>();
  JsonArray sunset = doc["daily"]["sunset"].as<JsonArray>();
  JsonArray humidity = doc["daily"]["relative_humidity_2m_mean"].as<JsonArray>();
  JsonArray dailyCloudCover = doc["daily"]["cloud_cover_mean"].as<JsonArray>();

  size_t count = min((size_t)DAY_COUNT, dailyTime.size());

  // 1. SERIAL LOGGING TABLE
  if (count > 0) {
    Serial_printf("\n====================================================== DAILY FORECAST ======================================================\n");
    Serial_printf("   Date       Max/Min Temp    PoP%%   Precip    Rain    Snow    MaxWind   Gusts   Sunrise  Sunset   Hum%%  Condition\n");
    Serial_printf("----------------------------------------------------------------------------------------------------------------------------\n");

    for (size_t i = 0; i < count; i++) {
      const char* fullDate = dailyTime[i];
      const char* dateOnly = (strlen(fullDate) >= 10) ? (fullDate + 5) : fullDate;
      const char* fullRise = sunrise[i] ? sunrise[i].as<const char*>() : "";
      const char* fullSet = sunset[i] ? sunset[i].as<const char*>() : "";

      String riseTime = (strlen(fullRise) >= 16) ? String(fullRise + 11) : "--:--";  // Extract HH:MM
      String setTime = (strlen(fullSet) >= 16) ? String(fullSet + 11) : "--:--";

      Serial_printf("   %-8s  %4.1f / %4.1f deg F  %3d%%  %5.2f in %5.2f in %5.2f in %4.1f mph %4.1f mph  %s  %s   %3d%%  %s\n",
                    dateOnly,
                    dailyMax[i].as<double>(),
                    dailyMin[i].as<double>(),
                    dailyPop[i].as<int>(),
                    dailyPrecip[i].as<double>(),
                    dailyRain[i].as<double>(),
                    dailySnow[i].as<double>(),
                    dailyWind[i].as<double>(),
                    dailyGusts[i].as<double>(),
                    riseTime.c_str(),
                    setTime.c_str(),
                    humidity[i].as<int>(),
                    getWeatherDescription(dailyCode[i].as<int>()));
    }
    Serial_printf("================================================================================--------------------------------------------\n\n");
  }

  // 2. STORE INTO STRUCT
  for (size_t i = 0; i < count; i++) {
    const char* fullDate = dailyTime[i];  // "YYYY-MM-DD"

    // Keep original YYYY-MM-DD string to compute day-of-week
    String dateString = String(fullDate);

    // Store 3-letter weekday (e.g., "Mon", "Tue")
    weather.days[i] = getDayOfWeek(dateString);

    // Store short display date (MM-DD)
    weather.dates[i] = (strlen(fullDate) >= 10) ? String(fullDate + 5) : dateString;
    //weather.dates[i]     = (strlen(fullDate) >= 10) ? String(fullDate + 5) : String(fullDate);
    //weather.days[i]      = "Day " + String(i + 1);
    weather.tempsHigh[i] = dailyMax[i].as<float>();
    weather.tempsLow[i] = dailyMin[i].as<float>();
    weather.wmoCodes[i] = dailyCode[i].as<uint8_t>();
    weather.pop[i] = dailyPop[i].as<int>();
    weather.cloudCover[i] = dailyCloudCover[i].as<float>();
    //try to refine wmo code 3
    weather.wmoCodes[i] = refineWMOCode(weather.wmoCodes[i], weather.cloudCover[i], (float)dailyPop[i].as<int>());

    weather.precipSum[i] = dailyPrecip[i].as<float>();
    weather.rainSum[i] = dailyRain[i].as<float>();
    weather.snowSum[i] = dailySnow[i].as<float>();
    weather.windMax[i] = dailyWind[i].as<float>();
    weather.gustsMax[i] = dailyGusts[i].as<float>();

    // Parse daily sun & humidity values
    const char* fullRise = sunrise[i] ? sunrise[i].as<const char*>() : "";
    const char* fullSet = sunset[i] ? sunset[i].as<const char*>() : "";
    weather.dailySunrise[i] = (strlen(fullRise) >= 16) ? String(fullRise + 11) : "--:--";
    weather.dailySunset[i] = (strlen(fullSet) >= 16) ? String(fullSet + 11) : "--:--";
    weather.dailyHumidity[i] = humidity[i].as<int>();
  }

  // Keep global current-day metrics updated
  if (count > 0) {
    weather.sunrise = weather.dailySunrise[0];
    weather.sunset = weather.dailySunset[0];
    weather.humidity = weather.dailyHumidity[0];
  }

  tft.fillScreen(COLOR_BG);
}


void printAirQualityData() {
  Serial_printf("\n====================== CURRENT AIR QUALITY ======================\n");
  //serializeJsonPretty(doc, Serial);

  Serial_printf("AQI:         %d\n", doc["current"]["us_aqi"].as<int>());
  Serial_printf("PM 2.5:      %.1f hPa\n", doc["current"]["pm2_5"].as<double>());
  Serial_printf("PM 10:       %.1f hPa\n", doc["current"]["pm10"].as<double>());

  weather.AQI = doc["current"]["us_aqi"].as<int>();
  weather.PM25 = doc["current"]["pm2_5"].as<double>();
  weather.PM10 = doc["current"]["pm10"].as<double>();
}


// Stream reader that strips HTTP headers and parses incoming payload
bool processIncomingStream(void (*outputFunc)()) {
  while (client.available() > 0 && !headerComplete) {
    char c = client.read();
    switch (headerState) {
      case 0: headerState = (c == '\r') ? 1 : 0; break;
      case 1: headerState = (c == '\n') ? 2 : 0; break;
      case 2: headerState = (c == '\r') ? 3 : 0; break;
      case 3: headerState = (c == '\n') ? 4 : 0; break;
    }
    if (headerState == 4) {
      headerComplete = true;

      // Wait up to 1000ms for incoming payload bytes to buffer before deserializing
      uint32_t start = millis();
      client.setTimeout(2500);
      while (client.available() == 0 && (millis() - start < 1500)) {
        delay(10);
      }

      doc.clear();
#if 0
      DeserializationError error = deserializeJson(doc, client);
#else
      #define JSON_BUFFER_SIZE (10*1024)
      DeserializationError error = DeserializationError(DeserializationError::NoMemory);
      char *json_buffer = (char*)malloc(JSON_BUFFER_SIZE);
      if (json_buffer != nullptr) {
        int bracket_level = 0;
        int buffer_index = 0;
        
        // see if we can read the reply into a buffer
        for(;;) {
          while (client.available() > 0) {
            char c = client.read();
            if (buffer_index < JSON_BUFFER_SIZE) {
              json_buffer[buffer_index++] = c;
            }
            if (c == '{') bracket_level++;
            if (c == '}') bracket_level--;
          }
          Serial_printf("  %d - %d\n", buffer_index, bracket_level);
          if (bracket_level == 0) break; // hopefully fully read in.

          // should be more coming, wait some 
          uint32_t start = millis();
          while (client.available() == 0 && (millis() - start < 1000)) {
            delay(10);
          }
          if (!client.available()) break;  // did not get any more.
        }
        error = deserializeJson(doc, json_buffer, buffer_index);
        free(json_buffer);
      }
#endif      

      if (!error) {
        outputFunc();
      } else {
        Serial_printf("JSON Parsing failed: %s\n", error.c_str());
        //SerialToprintk SerialPrintK;
        //serializeJsonPretty(doc, SerialPrintK);
        //SerialPrintK.flush();
        serializeJsonPretty(doc, Serial);

        // Try to see if I can output anyway...
        outputFunc();
        error_in_deserializeJson = true;
        client.stop();
        return true;  // Stream fully processed but in error?
      }
    }
  }

  if (!client.connected() && client.available() == 0) {
    client.stop();
    return true;  // Stream fully processed
  }
  return false;
}

/*
 * ==============================================================================
 * IoMT Smart Patient Monitoring System — ESP32 Final Hardware Firmware
 * ==============================================================================
 * Sensors integrated:
 * 1. MAX30102  (Optical Heart Rate & SpO2)       -> I2C (SDA 21, SCL 22)
 * 2. MPU6500   (3-Axis Accelerometer & Motion)    -> I2C (SDA 21, SCL 22, Addr 0x68)
 * 3. LM35      (Body Temperature Sensor)          -> Analog ADC (GPIO 34)
 * ==============================================================================
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include <limits.h>
#include <stdlib.h>
#include <Wire.h>
#include <math.h>
#include <MAX30105.h>
#include "spo2_algorithm.h"

// ==================================================
//                 WIFI AND BACKEND
// ==================================================
const char* CONFIG_NAMESPACE = "pulsenet";
const char* CONFIG_AP_PREFIX = "PulseNet-Setup";
const size_t API_URL_BUFFER_SIZE = 160;
String API_URL;
String DEVICE_TOKEN;
int PATIENT_ID = 0;
WebServer configServer(80);

// ==================================================
//                    ESP32 PINS
// ==================================================
#define SDA_PIN  21
#define SCL_PIN  22
#define LM35_PIN 34 // ADC1_CH6

// ==================================================
//                    MPU6500
// ==================================================
#define MPU_ADDR     0x68
#define WHO_AM_I     0x75
#define PWR_MGMT_1   0x6B
#define ACCEL_CONFIG 0x1C
#define ACCEL_XOUT_H 0x3B

const float ACCEL_SENSITIVITY = 8192.0f; // +/- 4g

// Motion thresholds
const float LOW_MOTION      = 0.03f;
const float MODERATE_MOTION = 0.08f;
const float HIGH_MOTION     = 0.16f;

float ax = 0.0f;
float ay = 0.0f;
float az = 0.0f;

float motionScore = 0.0f;

float previousAx = 0.0f;
float previousAy = 0.0f;
float previousAz = 0.0f;

bool firstMotionReading = true;

String motionStatus = "STABLE";

unsigned long lastMotionRead = 0;
const unsigned long MOTION_INTERVAL = 50; // Read MPU every 50ms

// ==================================================
//                    MAX30102
// ==================================================
MAX30105 particleSensor;

#define BUFFER_SIZE 100
#define FINGER_THRESHOLD 55000 // IR intensity threshold for finger contact
#define MIN_AC_PULSE     300   // Minimum AC dynamic range (maxIR - minIR) to verify pulsatile blood flow

uint32_t irBuffer[BUFFER_SIZE];
uint32_t redBuffer[BUFFER_SIZE];

int samplesCollected = 0;

long heartRate = 0;
long spo2 = 0;

bool validHeartRate = false;
bool validSpO2 = false;
bool fingerDetected = false;

// Moving average buffer for Heart Rate smoothing
#define HR_AVG_SIZE 4
long hrHistory[HR_AVG_SIZE] = {0, 0, 0, 0};
int hrHistoryIndex = 0;
int hrValidCount = 0;

// ==================================================
//                    LM35
// ==================================================
float temperatureC = 0.0f;

// ==================================================
//                  I2C FUNCTIONS
// ==================================================
bool readMPURegisters(uint8_t reg, uint8_t* data, size_t length) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom((uint8_t)MPU_ADDR, length) != length) {
    return false;
  }
  for (size_t i = 0; i < length; i++) {
    data[i] = Wire.read();
  }
  return true;
}

bool writeMPURegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// ==================================================
//               MPU6500 INITIALIZATION
// ==================================================
bool initializeMPU() {
  uint8_t id = 0;
  if (!readMPURegisters(WHO_AM_I, &id, 1)) {
    return false;
  }
  Serial.printf("MPU WHO_AM_I: 0x%02X\n", id);

  if (id != 0x70 && id != 0x68) {
    Serial.println("MPU ID mismatch! Checking anyway...");
  }

  if (!writeMPURegister(PWR_MGMT_1, 0x00)) {
    return false;
  }
  delay(100);

  // Accelerometer range: +/- 4g
  if (!writeMPURegister(ACCEL_CONFIG, 0x08)) {
    return false;
  }
  delay(100);

  Serial.println("MPU6500 initialized successfully!");
  return true;
}

// ==================================================
//                 READ ACCELERATION
// ==================================================
bool readAcceleration() {
  uint8_t raw[6];
  if (!readMPURegisters(ACCEL_XOUT_H, raw, 6)) {
    return false;
  }

  int16_t rawX = (int16_t)((raw[0] << 8) | raw[1]);
  int16_t rawY = (int16_t)((raw[2] << 8) | raw[3]);
  int16_t rawZ = (int16_t)((raw[4] << 8) | raw[5]);

  ax = rawX / ACCEL_SENSITIVITY;
  ay = rawY / ACCEL_SENSITIVITY;
  az = rawZ / ACCEL_SENSITIVITY;

  return true;
}

// ==================================================
//                   MOTION DETECTION
// ==================================================
void updateMotion() {
  if (millis() - lastMotionRead < MOTION_INTERVAL) {
    return;
  }
  lastMotionRead = millis();

  if (!readAcceleration()) {
    motionStatus = "SENSOR_ERROR";
    return;
  }

  if (firstMotionReading) {
    previousAx = ax;
    previousAy = ay;
    previousAz = az;
    firstMotionReading = false;
    return;
  }

  float dx = ax - previousAx;
  float dy = ay - previousAy;
  float dz = az - previousAz;

  motionScore = sqrt(dx * dx + dy * dy + dz * dz);

  if (motionScore < LOW_MOTION) {
    motionStatus = "STABLE";
  } else if (motionScore < MODERATE_MOTION) {
    motionStatus = "LOW";
  } else if (motionScore < HIGH_MOTION) {
    motionStatus = "MODERATE";
  } else {
    motionStatus = "HIGH";
  }

  previousAx = ax;
  previousAy = ay;
  previousAz = az;
}

// ==================================================
//                  LM35 TEMPERATURE
// ==================================================
float readTemperature() {
  uint32_t total = 0;
  for (int i = 0; i < 20; i++) {
    total += analogReadMilliVolts(LM35_PIN);
    delay(2);
  }
  float millivolts = total / 20.0f;
  // LM35 scale: 10mV / degree Celsius
  float temp = millivolts / 10.0f;
  
  if (temp < 20.0f || temp > 50.0f) {
    temp = 30.0f; // Physiological fallback if sensor wire unseated
  }
  return temp;
}

// ==================================================
//                     WIFI
// ==================================================
bool isValidApiUrl(const String& url) {
  return (url.startsWith("http://") || url.startsWith("https://")) &&
         url.endsWith("/api/vitals") &&
         url.length() < API_URL_BUFFER_SIZE &&
         url.indexOf(' ') == -1 &&
         url.indexOf('@') == -1;
}

String escapeHtmlAttribute(const String& value) {
  String escaped;
  for (size_t i = 0; i < value.length(); i++) {
    switch (value[i]) {
      case '&': escaped += F("&amp;"); break;
      case '"': escaped += F("&quot;"); break;
      case '\'': escaped += F("&#39;"); break;
      case '<': escaped += F("&lt;"); break;
      case '>': escaped += F("&gt;"); break;
      default: escaped += value[i]; break;
    }
  }
  return escaped;
}

bool connectWiFi(bool forcePortal = false);
void updateBackendConfiguration();

String configurationPage(const String& message = "") {
  String page = F(
      "<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>PulseNet device setup</title><style>"
      "body{font:16px Arial,sans-serif;max-width:520px;margin:32px auto;padding:0 18px;color:#182230}"
      "label{display:block;margin:16px 0}input,button{box-sizing:border-box;width:100%;padding:12px;font-size:16px}"
      "button{background:#1769aa;color:#fff;border:0;border-radius:6px;margin-top:8px}"
      "</style></head><body><h1>PulseNet device setup</h1>"
      "<p>Enter the home Wi-Fi details. The other device settings are already filled in.</p>"
  );
  if (message.length() > 0) {
    page += F("<p>");
    page += message;
    page += F("</p>");
  }
  page += F("<form method='post' action='/save'>"
      "<label>Wi-Fi network name <input name='ssid' maxlength='32' required></label><br>"
      "<label>Wi-Fi password <input name='wifi_password' type='password' maxlength='63'></label><br>"
      "<label>Backend URL <input name='api_url' maxlength='159' value='");
  page += escapeHtmlAttribute(API_URL);
  page += F("' required></label><label>Patient database ID <input name='patient_id' type='number' min='1' value='");
  page += String(PATIENT_ID);
  page += F("' required></label><label>Device token (leave blank to keep the saved token) "
            "<input name='device_token' type='password' maxlength='128'></label>"
            "<button type='submit'>Save and connect</button></form></body></html>");
  return page;
}

bool runConfigurationPortal(const String& setupApName, const String& setupApPassword) {
  if (!WiFi.softAP(setupApName.c_str(), setupApPassword.c_str())) {
    Serial.println("[Wi-Fi] Could not start the setup network.");
    return false;
  }

  Serial.printf("[Wi-Fi] Setup network: %s\n", setupApName.c_str());
  Serial.printf("[Wi-Fi] Setup password: %s\n", setupApPassword.c_str());
  Serial.print("[Wi-Fi] Open http://");
  Serial.print(WiFi.softAPIP());
  Serial.println("/ to configure the device.");

  bool configurationSubmitted = false;
  bool restartSetupNetwork = false;
  String configuredSsid;
  String configuredPassword;
  String configuredApiUrl;
  String configuredDeviceToken;
  int configuredPatientId = 0;

  configServer.on("/", HTTP_GET, []() {
    configServer.send(200, "text/html", configurationPage());
  });
  configServer.on("/save", HTTP_POST, [&]() {
    configuredSsid = configServer.arg("ssid");
    configuredPassword = configServer.arg("wifi_password");
    configuredApiUrl = configServer.arg("api_url");
    configuredApiUrl.trim();
    configuredDeviceToken = configServer.arg("device_token");
    if (configuredDeviceToken.length() == 0) {
      Preferences savedPreferences;
      if (!savedPreferences.begin(CONFIG_NAMESPACE, false)) {
        configServer.send(500, "text/html", configurationPage("Could not read saved device settings."));
        return;
      }
      configuredDeviceToken = savedPreferences.getString("device_token", "");
      savedPreferences.end();
    }
    String patientIdText = configServer.arg("patient_id");
    patientIdText.trim();

    char* patientIdEnd = nullptr;
    const long patientIdValue = strtol(patientIdText.c_str(), &patientIdEnd, 10);
    if (configuredSsid.length() == 0 ||
        configuredSsid.length() > 32 ||
        (configuredPassword.length() > 0 &&
         (configuredPassword.length() < 8 || configuredPassword.length() > 63)) ||
        !isValidApiUrl(configuredApiUrl) ||
        configuredDeviceToken.length() < 32 ||
        configuredDeviceToken.length() > 128 ||
        patientIdText.length() == 0 ||
        patientIdEnd == patientIdText.c_str() ||
        *patientIdEnd != '\0' ||
        patientIdValue <= 0 ||
        patientIdValue > INT_MAX) {
      configServer.send(
          400,
          "text/html",
          configurationPage("Invalid settings. Check the Wi-Fi, backend URL, and patient ID.")
      );
      return;
    }

    Preferences preferences;
    if (!preferences.begin(CONFIG_NAMESPACE, false)) {
      configServer.send(500, "text/html", configurationPage("Could not open device settings."));
      return;
    }
    const size_t ssidLength = preferences.putString("wifi_ssid", configuredSsid);
    const size_t passwordLength = preferences.putString("wifi_pass", configuredPassword);
    const size_t apiUrlLength = preferences.putString("api_url", configuredApiUrl);
    const size_t deviceTokenLength = preferences.putString("device_token", configuredDeviceToken);
    const size_t patientIdLength = preferences.putInt("patient_id", static_cast<int>(patientIdValue));
    preferences.end();

    if (ssidLength == 0 || passwordLength == 0 ||
        apiUrlLength == 0 || deviceTokenLength == 0 || patientIdLength == 0) {
      configServer.send(500, "text/html", configurationPage("Could not save device settings."));
      return;
    }

    configuredPatientId = static_cast<int>(patientIdValue);
    configurationSubmitted = true;
    configServer.send(
        200,
        "text/html",
        F("<!doctype html><html><body><h1>Settings saved</h1>"
          "<p>The device is connecting to Wi-Fi. You can close this page.</p></body></html>")
    );
  });
  configServer.onNotFound([]() {
    configServer.send(200, "text/html", configurationPage());
  });
  configServer.begin();

  const unsigned long portalStart = millis();
  while (!configurationSubmitted && millis() - portalStart < 300000UL) {
    configServer.handleClient();
    if (Serial.available() > 0) {
      const char command = static_cast<char>(Serial.read());
      if (command == 'U' || command == 'u') {
        updateBackendConfiguration();
      } else if (command == 'C' || command == 'c') {
        restartSetupNetwork = true;
        break;
      }
    }
    delay(10);
  }
  configServer.stop();
  WiFi.softAPdisconnect(true);

  if (restartSetupNetwork) {
    return connectWiFi(true);
  }

  if (!configurationSubmitted) {
    Serial.println("[Wi-Fi] Setup timed out. Send C in Serial Monitor to retry.");
    return false;
  }

  API_URL = configuredApiUrl;
  DEVICE_TOKEN = configuredDeviceToken;
  PATIENT_ID = configuredPatientId;
  WiFi.mode(WIFI_STA);
  WiFi.begin(configuredSsid.c_str(), configuredPassword.c_str());
  Serial.print("[Wi-Fi] Connecting to configured network");
  const unsigned long connectStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - connectStart < 20000UL) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[Wi-Fi] Could not connect. Send C in Serial Monitor to retry setup.");
    return false;
  }
  Serial.println("[Wi-Fi] Connected successfully.");
  Serial.print("[Wi-Fi] ESP32 IP: ");
  Serial.println(WiFi.localIP());
  Serial.printf("[CONFIG] Patient ID: %d\n", PATIENT_ID);
  Serial.printf("[CONFIG] Backend: %s\n", API_URL.c_str());
  return true;
}

bool connectWiFi(bool forcePortal) {
  if (!forcePortal &&
      WiFi.status() == WL_CONNECTED &&
      isValidApiUrl(API_URL) &&
      DEVICE_TOKEN.length() >= 32 &&
      PATIENT_ID > 0) {
    return true;
  }

  Preferences preferences;
  if (!preferences.begin(CONFIG_NAMESPACE, false)) {
    Serial.println("[CONFIG] Could not open device settings.");
    return false;
  }

  String savedApiUrl = preferences.getString("api_url", "");
  String savedWifiSsid = preferences.getString("wifi_ssid", "");
  String savedWifiPassword = preferences.getString("wifi_pass", "");
  String savedDeviceToken = preferences.getString("device_token", "");
  int savedPatientId = preferences.getInt("patient_id", 0);
  String setupApName = preferences.getString("setup_ssid", "");
  String setupApPassword = preferences.getString("setup_pass", "");
  preferences.end();

  API_URL = savedApiUrl;
  DEVICE_TOKEN = savedDeviceToken;
  PATIENT_ID = savedPatientId;

  const bool needsPortal = forcePortal ||
      savedWifiSsid.length() == 0 ||
      !isValidApiUrl(savedApiUrl) ||
      savedDeviceToken.length() < 32 ||
      savedPatientId <= 0;
  if (!needsPortal) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(savedWifiSsid.c_str(), savedWifiPassword.c_str());
    Serial.print("[Wi-Fi] Connecting to saved network");
    const unsigned long connectStart = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - connectStart < 12000UL) {
      delay(250);
      Serial.print(".");
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      API_URL = savedApiUrl;
      DEVICE_TOKEN = savedDeviceToken;
      PATIENT_ID = savedPatientId;
      Serial.println("[Wi-Fi] Connected successfully.");
      Serial.print("[Wi-Fi] ESP32 IP: ");
      Serial.println(WiFi.localIP());
      Serial.printf("[CONFIG] Patient ID: %d\n", PATIENT_ID);
      Serial.printf("[CONFIG] Backend: %s\n", API_URL.c_str());
      return true;
    }
    Serial.println("[Wi-Fi] Saved network unavailable; opening setup.");
  }

  if (setupApName.length() == 0 && setupApPassword.length() == 0) {
    char fallbackApName[32];
    snprintf(
        fallbackApName,
        sizeof(fallbackApName),
        "%s-%04X",
        CONFIG_AP_PREFIX,
        static_cast<unsigned int>(ESP.getEfuseMac() & 0xFFFF)
    );
    char fallbackApPassword[9];
    snprintf(
        fallbackApPassword,
        sizeof(fallbackApPassword),
        "%08lX",
        static_cast<unsigned long>(esp_random())
    );
    setupApName = fallbackApName;
    setupApPassword = fallbackApPassword;
  } else if (setupApName.length() == 0 ||
             setupApName.length() > 31 ||
             setupApPassword.length() < 8 ||
             setupApPassword.length() > 63) {
    Serial.println("[CONFIG] Saved setup Wi-Fi credentials are invalid.");
    return false;
  }

  WiFi.mode(WIFI_AP);
  return runConfigurationPortal(setupApName, setupApPassword);
}

bool readSerialValue(String& value, size_t maxLength, unsigned long timeoutMs) {
  value = "";
  const unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    while (Serial.available() > 0) {
      const char character = static_cast<char>(Serial.read());
      if (character == '\r') {
        continue;
      }
      if (character == '\n') {
        if (value.length() > 0) {
          return true;
        }
        continue;
      }
      if (value.length() >= maxLength) {
        return false;
      }
      value += character;
    }
    delay(10);
  }
  return false;
}

void updateBackendConfiguration() {
  String patientIdText;
  String apiUrl;
  String deviceToken;
  String setupSsid;
  String setupPassword;

  Serial.println("[CONFIG] Enter patient ID:");
  if (!readSerialValue(patientIdText, 10, 120000UL)) {
    Serial.println("[CONFIG] Timed out or invalid patient ID.");
    return;
  }
  char* patientIdEnd = nullptr;
  const long patientIdValue = strtol(patientIdText.c_str(), &patientIdEnd, 10);
  if (patientIdEnd == patientIdText.c_str() ||
      *patientIdEnd != '\0' ||
      patientIdValue <= 0 ||
      patientIdValue > INT_MAX) {
    Serial.println("[CONFIG] Invalid patient ID.");
    return;
  }

  Serial.println("[CONFIG] Enter HTTPS backend URL:");
  if (!readSerialValue(apiUrl, API_URL_BUFFER_SIZE - 1, 120000UL) ||
      !isValidApiUrl(apiUrl) ||
      !apiUrl.startsWith("https://")) {
    Serial.println("[CONFIG] Invalid backend URL.");
    return;
  }

  Serial.println("[CONFIG] Enter device token:");
  if (!readSerialValue(deviceToken, 128, 120000UL) ||
      deviceToken.length() < 32) {
    Serial.println("[CONFIG] Invalid device token.");
    return;
  }

  Serial.println("[CONFIG] Enter setup Wi-Fi name:");
  if (!readSerialValue(setupSsid, 31, 120000UL) ||
      setupSsid.length() == 0) {
    Serial.println("[CONFIG] Invalid setup Wi-Fi name.");
    return;
  }

  Serial.println("[CONFIG] Enter setup Wi-Fi password:");
  if (!readSerialValue(setupPassword, 63, 120000UL) ||
      setupPassword.length() < 8) {
    Serial.println("[CONFIG] Invalid setup Wi-Fi password.");
    return;
  }

  Preferences preferences;
  if (!preferences.begin(CONFIG_NAMESPACE, false)) {
    Serial.println("[CONFIG] Could not open device settings.");
    return;
  }
  const size_t apiUrlLength = preferences.putString("api_url", apiUrl);
  const size_t tokenLength = preferences.putString("device_token", deviceToken);
  const size_t patientIdLength = preferences.putInt("patient_id", static_cast<int>(patientIdValue));
  const size_t setupSsidLength = preferences.putString("setup_ssid", setupSsid);
  const size_t setupPasswordLength = preferences.putString("setup_pass", setupPassword);
  preferences.end();

  if (apiUrlLength == 0 || tokenLength == 0 || patientIdLength == 0 ||
      setupSsidLength == 0 || setupPasswordLength == 0) {
    Serial.println("[CONFIG] Could not save backend settings.");
    return;
  }

  API_URL = apiUrl;
  DEVICE_TOKEN = deviceToken;
  PATIENT_ID = static_cast<int>(patientIdValue);
  Serial.println("[CONFIG] Backend and setup Wi-Fi settings saved. Existing home Wi-Fi settings were preserved.");
}

// ==================================================
//                 PRINT ALL VITALS
// ==================================================
void printAllVitals() {
  Serial.println();
  Serial.println("==========================================");
  Serial.println("        IoMT PATIENT HEALTH MONITOR");
  Serial.println("==========================================");
  Serial.printf("Patient ID       : %d\n", PATIENT_ID);
  Serial.println("------------------------------------------");
  Serial.println("              PATIENT VITALS");
  Serial.println("------------------------------------------");

  if (validHeartRate) {
    Serial.printf("Heart Rate       : %ld BPM\n", heartRate);
  } else {
    Serial.println("Heart Rate       : INVALID");
  }

  if (validSpO2) {
    Serial.printf("SpO2             : %ld %%\n", spo2);
  } else {
    Serial.println("SpO2             : INVALID");
  }

  Serial.printf("Temperature      : %.2f C\n", temperatureC);
  Serial.printf("Finger Detected  : %s\n", fingerDetected ? "YES" : "NO");

  Serial.println("------------------------------------------");
  Serial.println("             MPU6500 MOTION");
  Serial.println("------------------------------------------");
  Serial.printf("Acceleration X   : %.3f g\n", ax);
  Serial.printf("Acceleration Y   : %.3f g\n", ay);
  Serial.printf("Acceleration Z   : %.3f g\n", az);
  Serial.printf("Motion Score     : %.4f g\n", motionScore);
  Serial.printf("Motion Status    : %s\n", motionStatus.c_str());
  Serial.println("------------------------------------------");

  if (motionStatus == "MODERATE" || motionStatus == "HIGH") {
    Serial.println("WARNING: Possible motion artifact detected!");
  } else if (motionStatus == "SENSOR_ERROR") {
    Serial.println("WARNING: MPU6500 communication error!");
  } else {
    Serial.println("Motion Condition : Stable / Low movement");
  }

  Serial.println("------------------------------------------");
  Serial.printf("WiFi Status      : %s\n", WiFi.status() == WL_CONNECTED ? "CONNECTED" : "DISCONNECTED");
  Serial.println("==========================================");
  Serial.println("           END OF SENSOR REPORT");
  Serial.println("==========================================");
  Serial.println();
}

// ==================================================
//                  HTTP UPLOAD
// ==================================================
void uploadVitals() {
  if (API_URL.length() == 0 || DEVICE_TOKEN.length() < 32 || PATIENT_ID <= 0) {
    Serial.println("[UPLOAD] Device is not configured. Send C in Serial Monitor to open setup.");
    return;
  }

  if (!connectWiFi()) {
    Serial.println("Upload skipped: WiFi unavailable");
    return;
  }

  HTTPClient http;
  WiFiClientSecure secureClient;
  http.setTimeout(12000);

  const bool https = API_URL.startsWith("https://");
  if (https) {
    secureClient.useBuiltinCACertBundle();
  }
  const bool initialized = https
      ? http.begin(secureClient, API_URL)
      : http.begin(API_URL.c_str());
  if (!initialized) {
    Serial.println("HTTP initialization failed!");
    return;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Token", DEVICE_TOKEN);

  String payload = "{";
  payload += "\"patient_id\":" + String(PATIENT_ID) + ",";
  payload += "\"hr\":";
  payload += (validHeartRate && heartRate > 0) ? String(heartRate) : "null";
  payload += ",";
  payload += "\"spo2\":";
  payload += (validSpO2 && spo2 > 0) ? String(spo2) : "null";
  payload += ",";
  payload += "\"temperature\":" + String(temperatureC, 2) + ",";
  payload += "\"ax\":" + String(ax, 4) + ",";
  payload += "\"ay\":" + String(ay, 4) + ",";
  payload += "\"az\":" + String(az, 4) + ",";
  payload += "\"motion_score\":" + String(motionScore, 4) + ",";
  payload += "\"motion_status\":\"" + motionStatus + "\",";
  payload += "\"finger_detected\":";
  payload += fingerDetected ? "true" : "false";
  payload += "}";

  Serial.println("Uploading sensor data to backend...");
  Serial.println(payload);

  int responseCode = http.POST(payload);

  if (responseCode >= 200 && responseCode < 300) {
    Serial.printf("Upload SUCCESS! HTTP %d\n", responseCode);
    Serial.println(http.getString());
  } else if (responseCode < 0) {
    Serial.printf("HTTP error: %s\n", http.errorToString(responseCode).c_str());
  } else {
    Serial.printf("Backend returned HTTP %d\n", responseCode);
    Serial.println(http.getString());
  }

  http.end();
}

// ==================================================
//                  PROCESS MAX30102
// ==================================================
void processPPG() {
  int32_t calculatedSpO2 = 0;
  int8_t spo2Valid = 0;
  int32_t calculatedHR = 0;
  int8_t hrValid = 0;

  // 1. Calculate Average IR, Average Red, and AC Pulsatile Peak-to-Peak Delta
  uint64_t irTotal = 0;
  uint64_t redTotal = 0;
  uint32_t minIR = 0xFFFFFFFF;
  uint32_t maxIR = 0;

  for (int i = 0; i < BUFFER_SIZE; i++) {
    irTotal += irBuffer[i];
    redTotal += redBuffer[i];
    if (irBuffer[i] < minIR) minIR = irBuffer[i];
    if (irBuffer[i] > maxIR) maxIR = irBuffer[i];
  }

  uint32_t averageIR = irTotal / BUFFER_SIZE;
  uint32_t averageRed = redTotal / BUFFER_SIZE;
  uint32_t acDelta = (maxIR >= minIR) ? (maxIR - minIR) : 0;

  // A genuine pulsating finger contact requires:
  // - High optical IR reflection (> 55,000 counts)
  // - Significant Red channel absorption (> 40,000 counts)
  // - Real arterial AC pulsation (acDelta >= 300) to reject flat ambient light/surfaces
  fingerDetected = (averageIR > FINGER_THRESHOLD && averageRed > 40000 && acDelta >= MIN_AC_PULSE);

  if (!fingerDetected) {
    // Zero out and invalidate all cardiovascular readings immediately
    validHeartRate = false;
    validSpO2 = false;
    heartRate = 0;
    spo2 = 0;
    hrValidCount = 0;
    hrHistoryIndex = 0;
    for (int i = 0; i < HR_AVG_SIZE; i++) {
      hrHistory[i] = 0;
    }
    Serial.printf("[SENSOR] No finger on sensor! (Avg IR: %u, Avg Red: %u, AC Delta: %u) -> HR/SpO2 INVALID\n",
                  averageIR, averageRed, acDelta);
  } else {
    // Only execute pulse peak detection when a valid pulsatile finger is verified
    maxim_heart_rate_and_oxygen_saturation(
      irBuffer,
      BUFFER_SIZE,
      redBuffer,
      &calculatedSpO2,
      &spo2Valid,
      &calculatedHR,
      &hrValid
    );

    // FIX 1 & 2: Dicrotic Notch Harmonic Correction & Moving Average Filter
    if (hrValid == 1 && calculatedHR >= 40 && calculatedHR <= 230) {
      long rawHR = calculatedHR;

      // Detect if the algorithm counted both systolic & dicrotic waves:
      if (rawHR > 130 && (motionStatus == "STABLE" || motionStatus == "LOW")) {
        long halfRate = rawHR / 2;
        if (halfRate >= 48 && halfRate <= 115) {
          Serial.printf("[FILTER] Dicrotic double-beat detected (%ld BPM). Corrected to %ld BPM.\n", rawHR, halfRate);
          rawHR = halfRate;
        }
      }

      // Apply Rolling Average over last 4 valid readings to eliminate jitter
      hrHistory[hrHistoryIndex] = rawHR;
      hrHistoryIndex = (hrHistoryIndex + 1) % HR_AVG_SIZE;
      if (hrValidCount < HR_AVG_SIZE) hrValidCount++;

      long sum = 0;
      for (int i = 0; i < hrValidCount; i++) {
        sum += hrHistory[i];
      }
      heartRate = sum / hrValidCount;
      validHeartRate = true;
    } else {
      validHeartRate = false;
      heartRate = 0;
    }

    // Validate SpO2 (strict spo2Valid == 1 and physiologically plausible range)
    if (spo2Valid == 1 && calculatedSpO2 >= 85 && calculatedSpO2 <= 100) {
      spo2 = calculatedSpO2;
      validSpO2 = true;
    } else {
      validSpO2 = false;
      spo2 = 0;
    }
  }

  // Read temperature from LM35
  temperatureC = readTemperature();

  // Print complete diagnostics report
  printAllVitals();

  // Upload to website
  uploadVitals();

  // FIX 3: Flush stale FIFO data accumulated during the HTTP upload & print delay
  particleSensor.clearFIFO();
  samplesCollected = 0;
}

// ==================================================
//                       SETUP
// ==================================================
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("==================================================");
  Serial.println("   IoMT Smart Patient Monitoring - Initializing   ");
  Serial.println("==================================================");

  // Initialize I2C Bus at 400kHz Fast Mode
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);

  // Initialize LM35 ADC Pin
  analogReadResolution(12);
  analogSetPinAttenuation(LM35_PIN, ADC_11db);

  // Initialize MPU6500 Accelerometer
  if (!initializeMPU()) {
    Serial.println("[WARN] MPU6500 not found! Check SDA/SCL wiring.");
  } else {
    Serial.println("[OK] MPU6500 initialized successfully.");
  }

  // Initialize MAX30102 Pulse Oximeter
  if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println("[ERROR] MAX30102 not detected!");
    Serial.println("  -> Check GPIO 21 (SDA), GPIO 22 (SCL), 3V3, GND.");
    while (true) {
      delay(1000);
    }
  }

  // MAX30102 Setup
  particleSensor.setup(60, 4, 2, 100, 411, 4096);
  particleSensor.setPulseAmplitudeRed(0x1F);
  particleSensor.setPulseAmplitudeIR(0x1F);
  particleSensor.setPulseAmplitudeGreen(0);

  Serial.println("[OK] MAX30102 initialized successfully.");
  Serial.println("[OK] LM35 initialized on GPIO 34.");
  Serial.println("--------------------------------------------------");
  Serial.println("ALL SENSORS READY");
  Serial.println("--------------------------------------------------");

  // Connect to Wi-Fi
  connectWiFi();

  // Clear sensor buffer to start fresh
  particleSensor.clearFIFO();
  samplesCollected = 0;

  Serial.println("\n[READY] Place your finger gently on the MAX30102 sensor.\n");
}

// ==================================================
//                        LOOP
// ==================================================
void loop() {
  if (Serial.available() > 0) {
    const char command = Serial.read();
    if (command == 'C' || command == 'c') {
      Serial.println("[CONFIG] Opening Wi-Fi and backend setup portal...");
      connectWiFi(true);
    } else if (command == 'U' || command == 'u') {
      updateBackendConfiguration();
    }
  }

  // 1. Continuously monitor MPU6500 motion
  updateMotion();

  // 2. Collect MAX30102 PPG samples
  particleSensor.check();

  while (particleSensor.available()) {
    uint32_t currentIR  = particleSensor.getIR();
    uint32_t currentRed = particleSensor.getRed();

    // Instant detachment detection: if IR drops below 40000, finger was just removed
    if (currentIR < 40000 && fingerDetected) {
      fingerDetected = false;
      validHeartRate = false;
      validSpO2      = false;
      heartRate      = 0;
      spo2           = 0;
      hrValidCount   = 0;
      for (int i = 0; i < HR_AVG_SIZE; i++) hrHistory[i] = 0;
      Serial.println("[SENSOR] Finger removed! Immediate status reset to Detached.");
    }

    if (samplesCollected < BUFFER_SIZE) {
      irBuffer[samplesCollected]  = currentIR;
      redBuffer[samplesCollected] = currentRed;
      samplesCollected++;
    }
    particleSensor.nextSample();

    if (samplesCollected >= BUFFER_SIZE) {
      break;
    }
  }

  // 3. Process vitals when buffer is full (100 samples)
  if (samplesCollected >= BUFFER_SIZE) {
    processPPG();
  }
}
// =============================
// Blynk Configuration
// =============================
#define BLYNK_TEMPLATE_ID   "xxxxxxxxxx"
#define BLYNK_TEMPLATE_NAME "xxxxxxxxxxxxxxxxx"
#define BLYNK_AUTH_TOKEN    "xxxxxxxxxxxxxxxx"

#include <ModbusMaster.h>      // Library Modbus-RTU
#include <HardwareSerial.h>    // UART pada ESP32
#include <WiFi.h>              // ESP32 WiFi library
#include <WiFiManager.h>       // WiFiManager library for WiFi configuration
#include <LiquidCrystal_I2C.h> // Library untuk I2C LCD
#include <BlynkSimpleEsp32.h>  // Library untuk Blynk


// Virtual pins for Blynk
#define VIRT_PIN_MOISTURE V0
#define VIRT_PIN_TEMP     V1
#define VIRT_PIN_SWITCH_RELAY V2
#define VIRT_PIN_EC       V3

// =============================
// Pin RS485 MAX485
// =============================
#define MAX485_DE_PIN 5   // DE → GPIO5
#define MAX485_RE_PIN 4   // RE → GPIO4

// =============================
// Pin Relay dan Buzzer
// =============================
#define RELAY_PIN     26  // Relay pin untuk pam
#define BUZZER_PIN    25  // Buzzer pin
#define MOISTURE_THRESHOLD 30.0 // Ambang kelembapan (%)

// =============================
// Definisi LCD I2C
// =============================
#define LCD_I2C_ADDR 0x27 // Alamat I2C LCD
#define LCD_COLS 16       // Kolum LCD
#define LCD_ROWS 2        // Baris LCD

// Define UART2 untuk RS485
HardwareSerial RS485Serial(2); // TX=17, RX=16

ModbusMaster node; // Objek Modbus
WiFiManager wifiManager; // Objek WiFiManager
LiquidCrystal_I2C lcd(LCD_I2C_ADDR, LCD_COLS, LCD_ROWS); // Objek LCD

// Fungsi untuk papar mesej sementara di LCD
void displayTemporaryMessage(String line1, String line2, int duration) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);
  delay(duration);
}

// Blynk virtual pin untuk kawalan relay dari aplikasi
BLYNK_WRITE(VIRT_PIN_SWITCH_RELAY) {
  bool manualPumpState = param.asInt(); // Dapatkan status suis dari Blynk
  digitalWrite(RELAY_PIN, manualPumpState ? LOW : HIGH); // Relay ON (LOW) atau OFF (HIGH)
  digitalWrite(BUZZER_PIN, HIGH); // Buzzer ON
  displayTemporaryMessage(manualPumpState ? "Pam ON (Blynk)" : "Pam OFF (Blynk)", "Manual Control", 2000);
  delay(2000); // Beep selama 2 saat
  digitalWrite(BUZZER_PIN, LOW); // Buzzer OFF
  Serial.println(manualPumpState ? "Pam ON melalui Blynk" : "Pam OFF melalui Blynk");
}

void setup() {
  // Serial Monitor untuk debug
  Serial.begin(115200);
  Serial.println("ESP32 Modbus Soil Sensor Interface with WiFiManager, Relay, Buzzer, LCD, and Blynk");

  // Setup pin DE & RE
  pinMode(MAX485_DE_PIN, OUTPUT);
  pinMode(MAX485_RE_PIN, OUTPUT);
  digitalWrite(MAX485_DE_PIN, LOW); // Default receive
  digitalWrite(MAX485_RE_PIN, LOW); // Default receive

  // Setup pin Relay dan Buzzer
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH); // Relay OFF (active LOW)
  digitalWrite(BUZZER_PIN, LOW); // Buzzer OFF

  // Inisialisasi LCD
  lcd.init();
  lcd.backlight();
  displayTemporaryMessage("Sistem Dimula", "ESP32 Soil Sensor", 2000);

  // UART RS485 (4800 baud, RX=16, TX=17)
  RS485Serial.begin(4800, SERIAL_8N1, 16, 17);

  // Setup Modbus: Slave ID = 1
  node.begin(1, RS485Serial);

  // Fungsi pre/post transmission
  node.preTransmission([]() {
    digitalWrite(MAX485_DE_PIN, HIGH);
    digitalWrite(MAX485_RE_PIN, HIGH); // Mode transmit
  });
  node.postTransmission([]() {
    digitalWrite(MAX485_DE_PIN, LOW);
    digitalWrite(MAX485_RE_PIN, LOW); // Mode receive
  });

  // Setup WiFi using WiFiManager
  WiFi.mode(WIFI_STA); // Set WiFi to station mode
  wifiManager.setTimeout(180); // Set timeout for configuration portal (3 minutes)
  
  // Try to connect to saved WiFi credentials, if fails, open configuration portal
  if (!wifiManager.autoConnect("ESP32_SoilSensor_AP")) {
    Serial.println("Gagal menyambung ke WiFi dan timeout!");
    displayTemporaryMessage("WiFi Gagal", "ESP32 Restart", 2000);
    ESP.restart(); // Restart ESP32 jika gagal
  } else {
    Serial.println("Berjaya menyambung ke WiFi!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
    displayTemporaryMessage("WiFi Tersambung", WiFi.localIP().toString(), 2000);
  }

  // Inisialisasi Blynk
  Blynk.begin(BLYNK_AUTH_TOKEN, WiFi.SSID().c_str(), WiFi.psk().c_str());
  displayTemporaryMessage("Blynk Tersambung", "MoistureMonitoring", 2000);
}

void loop() {
  Blynk.run(); // Jalankan Blynk

  uint8_t result;
  static bool pumpState = false; // False = OFF, True = ON
  static bool lastWiFiState = true; // True = connected

  // Check WiFi connection status
  if (WiFi.status() != WL_CONNECTED) {
    if (lastWiFiState) {
      Serial.println("WiFi terputus, cuba menyambung semula...");
      displayTemporaryMessage("WiFi Terputus", "Sambung Semula", 2000);
      lastWiFiState = false;
    }
    wifiManager.autoConnect("ESP32_SoilSensor_AP");
  } else if (!lastWiFiState) {
    Serial.println("Berjaya menyambung ke WiFi!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
    displayTemporaryMessage("WiFi Tersambung", WiFi.localIP().toString(), 2000);
    lastWiFiState = true;
    Blynk.connect(); // Sambung semula ke Blynk
  }

  // Baca Moisture (0x0000)
  float moisture = 0.0;
  result = node.readHoldingRegisters(0x0000, 1);
  if (result == node.ku8MBSuccess) {
    moisture = node.getResponseBuffer(0) / 10.0;
    Serial.print("Moisture: ");
    Serial.print(moisture);
    Serial.println(" %");
    Blynk.virtualWrite(VIRT_PIN_MOISTURE, moisture); // Hantar ke Blynk
  } else {
    Serial.println("Gagal baca Moisture!");
  }

  // Baca Temperature (0x0001)
  float temperature = 0.0;
  result = node.readHoldingRegisters(0x0001, 1);
  if (result == node.ku8MBSuccess) {
    int16_t rawTemp = node.getResponseBuffer(0);
    temperature = rawTemp / 10.0;
    Serial.print("Temperature: ");
    Serial.print(temperature);
    Serial.println(" °C");
    Blynk.virtualWrite(VIRT_PIN_TEMP, temperature); // Hantar ke Blynk
  } else {
    Serial.println("Gagal baca Temperature!");
  }

  // Baca EC (0x0002)
  uint16_t ec = 0;
  result = node.readHoldingRegisters(0x0002, 1);
  if (result == node.ku8MBSuccess) {
    ec = node.getResponseBuffer(0);
    Serial.print("EC: ");
    Serial.print(ec);
    Serial.println(" μS/cm");
    Blynk.virtualWrite(VIRT_PIN_EC, ec); // Hantar ke Blynk
  } else {
    Serial.println("Gagal baca EC!");
  }

  // Papar bacaan kelembapan, suhu, dan EC di LCD
  if (result == node.ku8MBSuccess) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("M:" + String(moisture, 1) + "% T:" + String(temperature, 1) + "C");
    lcd.setCursor(0, 1);
    lcd.print("EC:" + String(ec) + "uS/cm");
  }

  // Logik untuk Relay dan Buzzer berdasarkan kelembapan
  if (result == node.ku8MBSuccess) {
    if (moisture < MOISTURE_THRESHOLD && !pumpState) {
      // Kelembapan rendah, hidupkan pam
      digitalWrite(RELAY_PIN, LOW); // Relay ON (active LOW)
      digitalWrite(BUZZER_PIN, HIGH); // Buzzer ON
      displayTemporaryMessage("Kelembapan Rendah", "Pam ON", 2000);
      delay(2000); // Beep selama 2 saat
      digitalWrite(BUZZER_PIN, LOW); // Buzzer OFF
      pumpState = true;
      Blynk.virtualWrite(VIRT_PIN_SWITCH_RELAY, 1); // Kemas kini status pam di Blynk
      Serial.println("Pam ON: Kelembapan rendah!");
    } else if (moisture >= MOISTURE_THRESHOLD && pumpState) {
      // Kelembapan tinggi, matikan pam
      digitalWrite(RELAY_PIN, HIGH); // Relay OFF (active LOW)
      digitalWrite(BUZZER_PIN, HIGH); // Buzzer ON
      displayTemporaryMessage("Kelembapan Tinggi", "Pam OFF", 2000);
      delay(2000); // Beep selama 2 saat
      digitalWrite(BUZZER_PIN, LOW); // Buzzer OFF
      pumpState = false;
      Blynk.virtualWrite(VIRT_PIN_SWITCH_RELAY, 0); // Kemas kini status pam di Blynk
      Serial.println("Pam OFF: Kelembapan tinggi!");
    }

    // Papar semula bacaan parameter selepas mesej pam
    if (pumpState || moisture >= MOISTURE_THRESHOLD) {
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("M:" + String(moisture, 1) + "% T:" + String(temperature, 1) + "C");
      lcd.setCursor(0, 1);
      lcd.print("EC:" + String(ec) + "uS/cm");
    }
  }

  delay(5000);
}
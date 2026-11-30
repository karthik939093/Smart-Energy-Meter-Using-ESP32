#define BLYNK_TEMPLATE_ID "YOUR_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "Smart Energy Meter"
#define BLYNK_AUTH_TOKEN "YOUR_BLYNK_AUTH_TOKEN"

#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// LCD address may be 0x27 or 0x3F depending on the module.
LiquidCrystal_I2C lcd(0x27, 16, 2);

char ssid[] = "YOUR_WIFI_NAME";
char pass[] = "YOUR_WIFI_PASSWORD";

// Hardware pins based on the supplied project document.
const int VOLTAGE_PIN = 34;  // ZMPT101B OUT
const int CURRENT_PIN = 35;  // SCT-013 OUT
const int RELAY_PIN = 5;     // Relay IN
const int BUZZER_PIN = 18;   // Buzzer +

 // ADC and calibration (calibration values must be tuned for your sensors).
const int ADC_MIDPOINT = 2048;       // Approximately 1.65 V on 12-bit ADC
const float ADC_REF_VOLTAGE = 3.3;
const int ADC_MAX_VALUE = 4095;

const float VOLTAGE_CAL = 230.0;  // Adjust for your ZMPT101B module
const float CURRENT_CAL = 30.0;   // Adjust for your SCT-013 module

// Current above this threshold while relay is OFF is treated as suspected theft.
const float THEFT_CURRENT_THRESHOLD = 0.2;  // A

// Blynk virtual pins:
// V0 - Voltage
// V1 - Current
// V2 - Power
// V3 - Relay control button
// V4 - Theft status (0 = normal, 1 = theft)

BlynkTimer timer;

bool relayState = false;       // false = OFF, true = ON
bool theftAlarmActive = false;

// Read RMS voltage at the sensor output.
float readACRMS(int pin, int samples, int sampleDelayMicros) {
  long sumSquares = 0;

  for (int i = 0; i < samples; i++) {
    int raw = analogRead(pin);
    float diff = (float)raw - (float)ADC_MIDPOINT;
    sumSquares += (long)(diff * diff);
    delayMicroseconds(sampleDelayMicros);
  }

  float meanSquare = (float)sumSquares / (float)samples;
  float rmsCounts = sqrt(meanSquare);

  // Returns sensor-output Vrms; calibration is applied later.
  return rmsCounts * (ADC_REF_VOLTAGE / ADC_MAX_VALUE);
}

// Check for current while the relay is OFF.
void checkTheft(float current) {
  if (current < 0.02) {
    current = 0;  // Remove small noise
  }

  bool theftDetected =
      (!relayState && (current > THEFT_CURRENT_THRESHOLD));

  if (theftDetected && !theftAlarmActive) {
    // New theft event
    theftAlarmActive = true;
    digitalWrite(BUZZER_PIN, HIGH);
    Blynk.virtualWrite(V4, 1);
    Serial.println(">>> THEFT DETECTED! <<<");

    // Configure the "power_theft" event in your Blynk template.
    Blynk.logEvent("power_theft",
                   "Power theft suspected: current with relay OFF.");
  } else if (!theftDetected && theftAlarmActive) {
    // Theft cleared
    theftAlarmActive = false;
    digitalWrite(BUZZER_PIN, LOW);
    Blynk.virtualWrite(V4, 0);
    Serial.println("Theft cleared.");
  } else if (!theftDetected && !theftAlarmActive) {
    // Normal condition
    digitalWrite(BUZZER_PIN, LOW);
    Blynk.virtualWrite(V4, 0);
  }
}

// Periodic sensor reading, Blynk update, and LCD update.
void sendSensorData() {
  float vSensor = readACRMS(VOLTAGE_PIN, 1000, 200);
  float iSensor = readACRMS(CURRENT_PIN, 1000, 200);

  float voltage = vSensor * VOLTAGE_CAL;
  float current = iSensor * CURRENT_CAL;

  if (current < 0.02) {
    current = 0;  // Remove small noise
  }

  float power = voltage * current;

  // Check theft first (updates theftAlarmActive).
  checkTheft(current);

  // Serial monitor
  Serial.print("V=");
  Serial.print(voltage, 1);
  Serial.print(" I=");
  Serial.print(current, 3);
  Serial.print(" P=");
  Serial.print(power, 1);
  Serial.print(" Relay=");
  Serial.println(relayState ? "ON" : "OFF");

  // Blynk updates
  Blynk.virtualWrite(V0, voltage);
  Blynk.virtualWrite(V1, current);
  Blynk.virtualWrite(V2, power);

  // LCD display: line 1 shows voltage and current.
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("V:");
  lcd.print(voltage, 0);
  lcd.print(" I:");
  lcd.print(current, 2);

  // LCD display: line 2 shows power and theft status.
  lcd.setCursor(0, 1);
  lcd.print("P:");
  lcd.print(power, 0);
  lcd.print("W ");

  if (theftAlarmActive) {
    lcd.print("THFT");
  } else {
    lcd.print("OK ");
  }
}

// Blynk button to control the relay.
BLYNK_WRITE(V3) {
  int state = param.asInt();  // 0 or 1 from the app
  relayState = (state == 1);
  digitalWrite(RELAY_PIN, relayState ? HIGH : LOW);
}

void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  pinMode(VOLTAGE_PIN, INPUT);
  pinMode(CURRENT_PIN, INPUT);

  // I2C: default ESP32 pins SDA = 21, SCL = 22.
  Wire.begin();
  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print(" Smart Meter ");
  lcd.setCursor(0, 1);
  lcd.print(" Theft Alert ");

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  timer.setInterval(1000L, sendSensorData);  // Read every 1 second
}

void loop() {
  Blynk.run();
  timer.run();
}

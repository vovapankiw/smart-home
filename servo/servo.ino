/*
 * ESP32 fan control: one button for on/off, one for speed
 * --------------------------------------------------
 * Button 1 (GPIO 32): toggles the fan ON / OFF
 * Button 2 (GPIO 33): cycles speed 1 -> 2 -> 3 -> 1 (only while the fan is ON)
 *
 * Hardware: "130 DC motor" fan module with an L9110-style driver (pins INA / INB)
 *           and two push buttons wired between the GPIO and GND
 *           (the internal pull-ups are used, so no resistors are needed).
 *
 * Works with ESP32 Arduino core 2.x and 3.x.
 */

#include <Arduino.h>

// ---------- Pins ----------
const int BUTTON_POWER_PIN = 32;   // Button 1: on/off
const int BUTTON_SPEED_PIN = 33;   // Button 2: speed
const int FAN_INA_PIN      = 21;   // Fan module INA (PWM drives the speed)
const int FAN_INB_PIN      = 22;   // Fan module INB (held LOW = one direction)

// ---------- PWM settings ----------
const int PWM_FREQ       = 1000;   // 1 kHz
const int PWM_RESOLUTION = 8;      // 8-bit -> duty 0..255
const int PWM_CHANNEL    = 0;      // used only on core 2.x

// Three speeds (duty values). A small 130 motor often won't start below ~120,
// so if speed 1 doesn't spin on your module, raise the first value.
const int SPEED_DUTY[3] = {150, 200, 255};

// ---------- Debounce ----------
const unsigned long DEBOUNCE_MS = 50;

struct Button {
  int pin;
  int stableState;           // last debounced state
  int lastReading;           // last raw reading
  unsigned long lastChange;  // when the raw reading last changed
};

Button btnPower = {BUTTON_POWER_PIN, HIGH, HIGH, 0};
Button btnSpeed = {BUTTON_SPEED_PIN, HIGH, HIGH, 0};

// ---------- State ----------
bool fanOn = false;
int  speedIndex = 0;   // 0, 1, 2 -> speed 1, 2, 3

// ---------- PWM helpers (core 2.x vs 3.x API) ----------
void pwmInit() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(FAN_INA_PIN, PWM_FREQ, PWM_RESOLUTION);
#else
  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
  ledcAttachPin(FAN_INA_PIN, PWM_CHANNEL);
#endif
}

void pwmWrite(int duty) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(FAN_INA_PIN, duty);
#else
  ledcWrite(PWM_CHANNEL, duty);
#endif
}

// ---------- Fan control ----------
void applyFan() {
  if (fanOn) {
    pwmWrite(SPEED_DUTY[speedIndex]);
    Serial.printf("Fan ON, speed %d (duty %d)\n", speedIndex + 1, SPEED_DUTY[speedIndex]);
  } else {
    pwmWrite(0);
    Serial.println("Fan OFF");
  }
}

void startFan() {
  fanOn = true;
  speedIndex = 0;      // always start at speed 1
  pwmWrite(255);       // short full-power kick so the motor starts reliably
  delay(150);
  applyFan();
}

// Returns true once per press (on the HIGH -> LOW edge, after debounce)
bool wasPressed(Button &b) {
  int reading = digitalRead(b.pin);

  if (reading != b.lastReading) {
    b.lastChange = millis();
    b.lastReading = reading;
  }

  if ((millis() - b.lastChange) > DEBOUNCE_MS && reading != b.stableState) {
    b.stableState = reading;
    if (b.stableState == LOW) {   // pressed (pull-up: pressed = LOW)
      return true;
    }
  }
  return false;
}

// ---------- Arduino ----------
void setup() {
  Serial.begin(115200);

  pinMode(BUTTON_POWER_PIN, INPUT_PULLUP);
  pinMode(BUTTON_SPEED_PIN, INPUT_PULLUP);

  pinMode(FAN_INB_PIN, OUTPUT);
  digitalWrite(FAN_INB_PIN, LOW);   // fixed direction

  pwmInit();
  applyFan();                       // start with the fan off

  Serial.println("Ready: Button 1 = on/off, Button 2 = speed");
}

void loop() {
  // Button 1: on / off
  if (wasPressed(btnPower)) {
    if (fanOn) {
      fanOn = false;
      applyFan();
    } else {
      startFan();
    }
  }

  // Button 2: speed (ignored while the fan is off)
  if (wasPressed(btnSpeed) && fanOn) {
    speedIndex = (speedIndex + 1) % 3;
    applyFan();
  }
}
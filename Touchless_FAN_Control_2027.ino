#include <MD_Parola.h>
#include <MD_MAX72xx.h>
#include <SPI.h>
#include <Adafruit_NeoPixel.h>

// PIN ASSIGNMENT
#define SENSOR_PIN 27
#define FAN_PWM    21
#define TACH_PIN   34

#define DATA_PIN   23
#define CS_PIN      5
#define CLK_PIN    18

#define LED_PIN    13
#define LED_COUNT  12

#define PWM_FREQ 25000
#define PWM_RES  8

#define HARDWARE_TYPE MD_MAX72XX::GENERIC_HW
#define MAX_DEVICES 2

#define TARGET_RPM 1800

MD_Parola display(
  HARDWARE_TYPE,
  DATA_PIN,
  CLK_PIN,
  CS_PIN,
  MAX_DEVICES
);

Adafruit_NeoPixel strip(
  LED_COUNT,
  LED_PIN,
  NEO_GRBW + NEO_KHZ800
);

// SYSTEM VARIABLES
int stage = 0;
int speeds[] = {0, 30, 60, 100, 90};

bool lastRaw = HIGH;
bool stableState = HIGH;
bool longPress = false;

unsigned long changeTime = 0;
unsigned long handStart = 0;
unsigned long lastRPMTime = 0;
unsigned long lastLEDTime = 0;

volatile unsigned long pulses = 0;

portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

float rpm = 0;
float fanPercent = 0;

// PI CONTROLLER
float integral = 0;

const float Kp = 0.035;
const float Ki = 0.008;

// DISPLAY
char displayText[40];
bool showRPM = false;

// RGBW KNIGHT RIDER
int ledPosition = 0;
int ledDirection = 1;

uint16_t rainbowHue = 0;

// RPM INTERRUPT
void IRAM_ATTR countPulse() {

  portENTER_CRITICAL_ISR(&mux);

  pulses++;

  portEXIT_CRITICAL_ISR(&mux);
}

// PWM OUTPUT
void writeFan(float percent) {

  fanPercent = constrain(
    percent, 0.0f, 100.0f
  );

  int duty = 255 - round(
    fanPercent * 255.0 / 100.0
  );

  ledcWrite(FAN_PWM, duty);
}

// LED MATRIX
void updateDisplay() {

  if (showRPM) {

    snprintf(
      displayText,
      sizeof(displayText),
      "%d RPM",
      (int)(rpm + 0.5)
    );

  } else {

    switch (stage) {

      case 0:
        strcpy(displayText, "OFF");
        break;

      case 1:
        strcpy(displayText, "30%");
        break;

      case 2:
        strcpy(displayText, "60%");
        break;

      case 3:
        strcpy(displayText, "MAX");
        break;

      case 4:
        strcpy(
          displayText,
          "HAPPY NEW YEAR 2027"
        );
        break;
    }
  }

  display.displayClear();

  display.displayText(
    displayText,
    PA_CENTER,
    60,
    500,
    PA_SCROLL_LEFT,
    PA_SCROLL_LEFT
  );

  display.displayReset();
}

// CHANGE FAN STAGE
void setStage(int newStage) {

  stage = newStage;

  integral = 0;

  writeFan(speeds[stage]);

  showRPM = false;

  updateDisplay();

  strip.clear();
  strip.show();

  ledPosition = 0;
  ledDirection = 1;
  rainbowHue = 0;

  lastLEDTime = millis();

  Serial.print("STAGE: ");
  Serial.println(stage);

  if (stage == 4) {

    Serial.println("TARGET: 1800 RPM");
  }
}

// AUTOMATIC PI RPM CONTROL
void regulateRPM(float dt) {

  if (stage != 4) {
    return;
  }

  float error = TARGET_RPM - rpm;

  float nextIntegral = constrain(
    integral + error * dt,
    -3000.0f,
    3000.0f
  );

  float output =
    90.0 + Kp * error + Ki * nextIntegral;

  // ANTI-WINDUP
  if ((output <= 100 && output >= 0) ||
      (output > 100 && error < 0) ||
      (output < 0 && error > 0)) {

    integral = nextIntegral;
  }

  output =
    90.0 + Kp * error + Ki * integral;

  writeFan(output);
}

// KNIGHT RIDER RGBW ANIMATION
void updateRGB(unsigned long now) {

  if (stage == 0) {
    return;
  }

  // Animation speed follows measured RPM
const unsigned long interval = 96;

  if (now - lastLEDTime < interval) {
    return;
  }

  lastLEDTime = now;

  uint8_t red = 0;
  uint8_t green = 0;
  uint8_t blue = 0;

  // SELECT COLOR
  switch (stage) {

    case 1:
      green = 255;
      break;

    case 2:
      blue = 255;
      break;

    case 3:
      red = 255;
      break;
  }

  strip.clear();

  // KNIGHT RIDER WITH FADING TAIL
  for (int i = 0; i < 4; i++) {

    int pixel =
      ledPosition - i * ledDirection;

    if (pixel < 0 || pixel >= LED_COUNT) {
      continue;
    }

    uint8_t brightness = 255 >> i;

    if (stage == 4) {

      // RAINBOW KNIGHT RIDER
      uint16_t hue =
        rainbowHue - i * 7000;

      strip.setPixelColor(
        pixel,
        strip.gamma32(
          strip.ColorHSV(
            hue,
            255,
            brightness
          )
        )
      );

    } else {

      // SINGLE COLOR KNIGHT RIDER
      strip.setPixelColor(
        pixel,
        strip.Color(
          red >> i,
          green >> i,
          blue >> i,
          0
        )
      );
    }
  }

  strip.show();

  // REVERSE DIRECTION AT BOTH ENDS
  if (ledPosition >= LED_COUNT - 1) {

    ledDirection = -1;

  } else if (ledPosition <= 0) {

    ledDirection = 1;
  }

  ledPosition += ledDirection;

  rainbowHue += 4500;
}

// SETUP
void setup() {

  Serial.begin(115200);

  pinMode(SENSOR_PIN, INPUT);
  pinMode(TACH_PIN, INPUT);

  attachInterrupt(
    digitalPinToInterrupt(TACH_PIN),
    countPulse,
    FALLING
  );

  ledcAttach(
    FAN_PWM,
    PWM_FREQ,
    PWM_RES
  );

  writeFan(0);

  // MATRIX INITIALIZATION
  display.begin();

  display.setIntensity(3);

  display.displayClear();

  // RGBW INITIALIZATION
  strip.begin();

  strip.setBrightness(100);

  strip.clear();
  strip.show();

  setStage(0);

  lastRPMTime = millis();

  Serial.println(
    "TOUCHLESS TURBO CONTROL 2027"
  );

  Serial.println(
    "KNIGHT RIDER EDITION"
  );

  Serial.println("SYSTEM READY");
}

// MAIN LOOP
void loop() {

  unsigned long now = millis();

  bool raw = digitalRead(SENSOR_PIN);

  // SENSOR FILTER
  if (raw != lastRaw) {

    lastRaw = raw;

    changeTime = now;
  }

  if (now - changeTime >= 80 &&
      raw != stableState) {

    stableState = raw;

    if (stableState == LOW) {

      handStart = now;

      longPress = false;

    } else {

      if (!longPress) {

        setStage((stage + 1) % 5);
      }
    }
  }

  // HAND HELD FOR 3 SECONDS = STOP
  if (stableState == LOW &&
      !longPress &&
      now - handStart >= 3000) {

    setStage(0);

    longPress = true;

    Serial.println("STOP ACTIVATED");
  }

  // RPM MEASUREMENT EVERY SECOND
  if (now - lastRPMTime >= 1000) {

    unsigned long elapsed =
      now - lastRPMTime;

    portENTER_CRITICAL(&mux);

    unsigned long count = pulses;

    pulses = 0;

    portEXIT_CRITICAL(&mux);

    rpm = (count * 60000.0) /
          (2.0 * elapsed);

    lastRPMTime = now;

    regulateRPM(elapsed / 1000.0);

    Serial.print("STAGE: ");
    Serial.print(stage);

    Serial.print(" | PWM: ");
    Serial.print(fanPercent, 1);

    Serial.print(" % | RPM: ");
    Serial.println(rpm, 0);
  }

  // MATRIX ANIMATION
  if (display.displayAnimate()) {

    showRPM = !showRPM;

    updateDisplay();
  }

  // KNIGHT RIDER ANIMATION
  updateRGB(now);
}
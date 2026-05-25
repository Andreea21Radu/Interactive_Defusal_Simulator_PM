#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>
#include <DHT.h>
#include <string.h>
#include <math.h>

// aici setez valorile principale pentru lcd, senzori si joc

#define LCD_ADDR 0x27
#define LCD_COLS 16
#define LCD_ROWS 2

#define DHTTYPE DHT11

const uint8_t DHT_PIN = A3;
const uint8_t TOUCH_PIN = 2;
const uint8_t BUZZER_PIN = 3;
const uint8_t SWITCH_PIN = 12;

const uint8_t LED_R_PIN = A2;
const uint8_t LED_G_PIN = A1;
const uint8_t LED_B_PIN = A0;

// aici setez timpul total al jocului
const long GAME_TIME_SECONDS = 180;

// aici setez cu cat se mareste viteza timpului cand gresesc
const float SPEED_PENALTY_STEP = 0.15f;
const float MAX_COUNTDOWN_SPEED = 3.0f;

// aici setez baza pentru sunetul de ticait
const unsigned long TICK_BASE_MS = 1000;

// aici setez codul final pe care trebuie sa il introduc pe keypad
const char FINAL_CODE[] = "200321";
const uint8_t FINAL_CODE_LEN = sizeof(FINAL_CODE) - 1;

// aici setez valorile pentru mini-jocul de memorie
const uint8_t MEMORY_ROUNDS = 2;
const uint8_t MEMORY_MIN_TAPS = 2;
const uint8_t MEMORY_MAX_TAPS = 3;
const unsigned long MEMORY_INTERVAL_MIN_MS = 320;
const unsigned long MEMORY_INTERVAL_MAX_MS = 640;
const unsigned long MEMORY_MIN_TOLERANCE_MS = 180;
const float MEMORY_TEMPO_TOLERANCE = 0.35f;
const uint16_t MEMORY_BEEP_MIN_MS = 110;
const uint16_t MEMORY_BEEP_MAX_MS = 200;
const uint16_t MEMORY_BEEP_FREQ = 950;
const unsigned long TOUCH_DEBOUNCE_MS = 180;
const unsigned long MEMORY_INPUT_TIMEOUT_MS = 12000;
const unsigned long MEMORY_CONFIRM_MS = 1000;

// aici setez valorile pentru mini-jocul cu temperatura si umiditate
const float TEMP_NEEDED_DELTA = 1.0f;
const float HUMIDITY_NEEDED_DELTA = 1.0f;
const unsigned long DHT_READ_INTERVAL_MS = 2000;

// aici setez valorile pentru mini-jocul in care tin apasat pe touch
const unsigned long TOUCH_HOLD_TIME_MS = 3000;
const unsigned long TOUCH_RELEASE_GRACE_MS = 200;

// aici setez valorile pentru mini-jocul cu shake
const uint8_t REQUIRED_SHAKES = 5;
const unsigned long MPU_READ_INTERVAL_MS = 100;
const long SHAKE_THRESHOLD = 9000;
const unsigned long SHAKE_COOLDOWN_MS = 450;
const uint8_t MPU_MAX_FAILS = 10;
const uint8_t MPU_MAX_ZERO_READS = 3;

// aici setez clipirea led-ului cand jocul este oprit
const unsigned long OFF_BLINK_INTERVAL_MS = 500;

// aici setez scroll-ul de pe lcd in starea de standby
const unsigned long LCD_SCROLL_INTERVAL_MS = 320;
const uint8_t LCD_SCROLL_PAD_SPACES = 3;
const uint8_t LCD_SCROLL_HOLD_STEPS = 6;
const char OFF_SCROLL_LINE1[] = "STANDBY MODE - SAFE";
const char OFF_SCROLL_LINE2[] = "FLIP SWITCH ON";

// aici creez obiectele pentru lcd si dht

LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS);
DHT dht(DHT_PIN, DHTTYPE);

// aici setez keypad-ul 4x3

const byte ROWS = 4;
const byte COLS = 3;

char keys[ROWS][COLS] = {
  {'1', '2', '3'},
  {'4', '5', '6'},
  {'7', '8', '9'},
  {'*', '0', '#'}
};

// aici folosesc mapping-ul real calibrat pentru keypad
byte rowPins[ROWS] = {9, 4, 5, 7};
byte colPins[COLS] = {8, 10, 6};

Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// aici definesc toate starile jocului

enum GameState {
  STATE_WAIT_SWITCH,
  STATE_ARMED,
  STATE_MEMORY,
  STATE_TEMP,
  STATE_TOUCH_HOLD,
  STATE_SHAKE,
  STATE_SHOW_CODE,
  STATE_ENTER_CODE,
  STATE_DEFUSED,
  STATE_BOOM
};

GameState state = STATE_WAIT_SWITCH;

// aici tin variabilele generale pentru starea jocului si timp

unsigned long stateStartMillis = 0;
unsigned long countdownStartMillis = 0;
bool countdownStarted = false;
float countdownSpeed = 1.0f;
unsigned long lastTickMillis = 0;

// aici pastrez ultimele doua linii afisate ca sa nu rescriu lcd-ul inutil
char lastLine1[17] = "";
char lastLine2[17] = "";

// aici tin variabilele pentru mini-jocul de memorie
uint8_t memoryRoundIndex = 0;
uint8_t targetTaps = 0;
uint8_t userTaps = 0;
bool lastTouchState = false;
unsigned long lastTouchMillis = 0;
unsigned long memoryInputStartMillis = 0;
unsigned long memoryLastTapMillis = 0;
unsigned long memoryFirstTapMillis = 0;
uint16_t memoryIntervals[MEMORY_MAX_TAPS - 1];
uint16_t memoryBeeps[MEMORY_MAX_TAPS];
bool memoryPatternReady = false;

// aici tin variabilele pentru temperatura si umiditate
bool tempStarted = false;
float startTemperature = 0;
float startHumidity = 0;
unsigned long lastDHTReadMillis = 0;

// aici tin variabilele pentru touch hold
unsigned long touchHoldStartMillis = 0;
unsigned long lastTouchReleaseMillis = 0;
int lastTouchSecondShown = -1;

// aici tin variabilele pentru shake
uint8_t shakeCount = 0;
uint8_t lastShakeShown = 0;
int16_t lastAX = 0;
int16_t lastAY = 0;
int16_t lastAZ = 0;
bool hasLastAccel = false;
unsigned long lastMPUReadMillis = 0;
unsigned long lastShakeMillis = 0;
uint8_t mpuFailCount = 0;
uint8_t zeroReadCount = 0;
bool mpuReady = false;

// aici tin codul introdus de utilizator
char codeInput[FINAL_CODE_LEN + 1];
uint8_t codeInputLen = 0;

// aici tin variabilele pentru alarma de boom
unsigned long lastBoomToneMillis = 0;
bool boomToneToggle = false;

// aici tin variabilele pentru standby
unsigned long lastOffBlinkMillis = 0;
bool offBlinkOn = false;

// aici tin variabilele pentru scroll pe lcd
unsigned long lcdScrollLastMillis = 0;
uint8_t lcdScrollOffset = 0;
uint8_t lcdScrollMaxOffset = 0;
uint8_t lcdScrollHold = 0;
int8_t lcdScrollDir = 1;

// aici declar functiile ca sa pot organiza codul mai usor

bool isSwitchOn();
bool isCountdownState(GameState s);
long getRemainingSeconds();
int timeForLCD();

void setState(GameState newState);
void onEnterState(GameState newState);
void checkCountdown();
void updateTicking();
void applySpeedPenalty();
void updateOffScroll();
void buildScrollLine(const char *src, uint8_t offset, char *dest);
uint8_t getScrollMaxOffset(const char *src);
bool isTempoWithinTolerance(unsigned long deltaMs, unsigned long targetMs);

void setRGB(bool r, bool g, bool b);
void beep(uint16_t freq, uint16_t durationMs);
void successSound();
void errorSound();
void updateBoomAlarm();

void makeFixedLine(const char *src, char *dest);
void showLCD(const char *line1, const char *line2, bool force = false);

void handleWaitSwitch();
void handleArmed();
void handleMemory();
void handleTemp();
void handleTouchHold();
void handleShake();
void handleShowCode();
void handleEnterCode();
void handleBoom();

void startMemoryRound();
void memoryRoundSuccess();
void memoryErrorAndReplay();

void resetCodeInput();
void updateCodeDisplay();
void checkFinalCode();

bool writeMPU(uint8_t reg, uint8_t value);
bool initMPU();
bool readMPUAccel(int16_t &ax, int16_t &ay, int16_t &az);

int roundTemp(float value);

// aici pornesc componentele si pregatesc jocul

void setup() {
  Serial.begin(9600);

  pinMode(TOUCH_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(SWITCH_PIN, INPUT_PULLUP);

  pinMode(LED_R_PIN, OUTPUT);
  pinMode(LED_G_PIN, OUTPUT);
  pinMode(LED_B_PIN, OUTPUT);

  setRGB(false, false, false);
  noTone(BUZZER_PIN);

  Wire.begin();
  Wire.setClock(100000);

  lcd.init();
  lcd.backlight();

  dht.begin();

  keypad.setDebounceTime(40);
  keypad.setHoldTime(500);

  // folosesc o valoare citita analogic si micros ca sa am pattern-uri mai variate
  randomSeed(analogRead(DHT_PIN) ^ micros());

  setState(STATE_WAIT_SWITCH);
}

// aici rulez jocul in continuu

void loop() {
  // verific daca switch-ul a fost oprit in timpul jocului
  // daca este oprit, resetez jocul in starea de asteptare
  if (state != STATE_WAIT_SWITCH && !isSwitchOn()) {
    setState(STATE_WAIT_SWITCH);
    return;
  }

  checkCountdown();
  updateTicking();

  if (state == STATE_BOOM) {
    handleBoom();
    return;
  }

  switch (state) {
    case STATE_WAIT_SWITCH:
      handleWaitSwitch();
      break;

    case STATE_ARMED:
      handleArmed();
      break;

    case STATE_MEMORY:
      handleMemory();
      break;

    case STATE_TEMP:
      handleTemp();
      break;

    case STATE_TOUCH_HOLD:
      handleTouchHold();
      break;

    case STATE_SHAKE:
      handleShake();
      break;

    case STATE_SHOW_CODE:
      handleShowCode();
      break;

    case STATE_ENTER_CODE:
      handleEnterCode();
      break;

    case STATE_DEFUSED:
      // aici raman in starea de castig pana cand opresc switch-ul
      break;

    case STATE_BOOM:
      handleBoom();
      break;
  }
}

// aici citesc starea switch-ului

bool isSwitchOn() {
  // folosesc input pullup
  // daca citesc high inseamna ca switch-ul este deschis
  // daca citesc low inseamna ca switch-ul este inchis spre gnd
  return digitalRead(SWITCH_PIN) == LOW;
}

// aici verific daca starea curenta foloseste countdown-ul

bool isCountdownState(GameState s) {
  return s == STATE_MEMORY ||
         s == STATE_TEMP ||
         s == STATE_TOUCH_HOLD ||
         s == STATE_SHAKE ||
         s == STATE_SHOW_CODE ||
         s == STATE_ENTER_CODE;
}

// aici calculez cate secunde mai raman din joc

long getRemainingSeconds() {
  if (!countdownStarted) {
    return GAME_TIME_SECONDS;
  }

  unsigned long elapsedMs = millis() - countdownStartMillis;
  float elapsedSeconds = (elapsedMs / 1000.0f) * countdownSpeed;
  return GAME_TIME_SECONDS - (long)elapsedSeconds;
}

// aici pregatesc timpul pentru afisare pe lcd

int timeForLCD() {
  long remaining = getRemainingSeconds();

  if (remaining < 0) {
    remaining = 0;
  }

  if (remaining > 999) {
    remaining = 999;
  }

  return (int)remaining;
}

// aici verific daca timpul s-a terminat

void checkCountdown() {
  if (isCountdownState(state) && getRemainingSeconds() <= 0) {
    setState(STATE_BOOM);
  }
}

// aici schimb starea jocului

void setState(GameState newState) {
  state = newState;
  stateStartMillis = millis();
  onEnterState(newState);
}

// aici fac sunetul de ticait al bombei

void updateTicking() {
  if (!countdownStarted || !isCountdownState(state)) {
    return;
  }

  long remaining = getRemainingSeconds();

  if (remaining <= 0) {
    return;
  }

  unsigned long interval = (unsigned long)(TICK_BASE_MS / countdownSpeed);

  if (interval < 120) {
    interval = 120;
  }

  unsigned long now = millis();

  if (lastTickMillis == 0 || now - lastTickMillis >= interval) {
    lastTickMillis = now;

    uint16_t freq = 900;

    if (remaining <= 20) {
      freq = 1500;
    } else if (remaining <= 60) {
      freq = 1250;
    } else if (remaining <= 120) {
      freq = 1050;
    }

    tone(BUZZER_PIN, freq, 35);
  }
}

// aici cresc viteza countdown-ului cand gresesc

void applySpeedPenalty() {
  countdownSpeed += SPEED_PENALTY_STEP;

  if (countdownSpeed > MAX_COUNTDOWN_SPEED) {
    countdownSpeed = MAX_COUNTDOWN_SPEED;
  }

  lastTickMillis = 0;
}

// aici pregatesc fiecare stare cand intru in ea

void onEnterState(GameState newState) {
  switch (newState) {
    case STATE_WAIT_SWITCH:
      countdownStarted = false;
      countdownSpeed = 1.0f;
      lastTickMillis = 0;
      noTone(BUZZER_PIN);
      lastOffBlinkMillis = 0;
      offBlinkOn = false;
      lcdScrollLastMillis = 0;
      lcdScrollOffset = 0;
      lcdScrollDir = 1;
      lcdScrollHold = LCD_SCROLL_HOLD_STEPS;
      lcdScrollMaxOffset = getScrollMaxOffset(OFF_SCROLL_LINE1);
      setRGB(false, false, false);
      updateOffScroll();
      break;

    case STATE_ARMED:
      noTone(BUZZER_PIN);
      setRGB(true, false, false);
      showLCD("ARMED", "GOOD LUCK", true);
      stateStartMillis = millis();
      break;

    case STATE_MEMORY:
      if (!countdownStarted) {
        countdownStarted = true;
        countdownStartMillis = millis();
        lastTickMillis = 0;
      }

      setRGB(false, false, true);
      memoryRoundIndex = 0;
      memoryPatternReady = false;
      startMemoryRound();
      break;

    case STATE_TEMP:
      setRGB(true, true, false);
      tempStarted = false;
      startTemperature = 0;
      startHumidity = 0;
      lastDHTReadMillis = 0;
      showLCD("SENSE TEMP/HUM", "+1 CHANGE", true);
      break;

    case STATE_TOUCH_HOLD:
      setRGB(true, true, false);
      touchHoldStartMillis = 0;
      lastTouchReleaseMillis = 0;
      lastTouchSecondShown = -1;
      showLCD("TOUCH HOLD", "HOLD 3 SEC", true);
      break;

    case STATE_SHAKE:
      setRGB(true, true, false);
      shakeCount = 0;
      lastShakeShown = 0;
      hasLastAccel = false;
      lastMPUReadMillis = 0;
      lastShakeMillis = 0;
      mpuFailCount = 0;
      zeroReadCount = 0;
      mpuReady = initMPU();
      {
        char line2[17];
        snprintf(line2, sizeof(line2), "COUNT: 0/%d", REQUIRED_SHAKES);
        showLCD("SHAKE DEVICE", line2, true);
      }
      break;

    case STATE_SHOW_CODE:
      setRGB(false, true, true);
      beep(1300, 100);
      stateStartMillis = millis();
      break;

    case STATE_ENTER_CODE:
      setRGB(false, false, true);
      resetCodeInput();
      updateCodeDisplay();
      break;

    case STATE_DEFUSED:
      noTone(BUZZER_PIN);
      setRGB(false, true, false);
      showLCD("DEFUSED", "YOU WIN", true);
      successSound();
      break;

    case STATE_BOOM:
      setRGB(true, false, false);
      showLCD("BOOM", "GAME OVER", true);
      noTone(BUZZER_PIN);
      lastBoomToneMillis = 0;
      boomToneToggle = false;
      break;
  }
}

// aici transform un text intr-o linie fixa de 16 caractere pentru lcd

void makeFixedLine(const char *src, char *dest) {
  uint8_t i = 0;

  while (i < 16 && src[i] != '\0') {
    dest[i] = src[i];
    i++;
  }

  while (i < 16) {
    dest[i] = ' ';
    i++;
  }

  dest[16] = '\0';
}

// aici afisez doua linii pe lcd si evit sa rescriu daca textul este la fel

void showLCD(const char *line1, const char *line2, bool force) {
  char fixed1[17];
  char fixed2[17];

  makeFixedLine(line1, fixed1);
  makeFixedLine(line2, fixed2);

  if (!force && strcmp(fixed1, lastLine1) == 0 && strcmp(fixed2, lastLine2) == 0) {
    return;
  }

  lcd.setCursor(0, 0);
  lcd.print(fixed1);

  lcd.setCursor(0, 1);
  lcd.print(fixed2);

  strcpy(lastLine1, fixed1);
  strcpy(lastLine2, fixed2);
}

// aici calculez cat poate sa se miste textul pentru scroll

uint8_t getScrollMaxOffset(const char *src) {
  size_t len = strlen(src);

  if (len <= 16) {
    return 0;
  }

  size_t total = len + (LCD_SCROLL_PAD_SPACES * 2);

  if (total <= 16) {
    return 0;
  }

  return (uint8_t)(total - 16);
}

// aici construiesc o linie de scroll pentru lcd

void buildScrollLine(const char *src, uint8_t offset, char *dest) {
  size_t len = strlen(src);

  if (len <= 16) {
    makeFixedLine(src, dest);
    return;
  }

  for (uint8_t i = 0; i < 16; i++) {
    size_t idx = offset + i;

    if (idx < LCD_SCROLL_PAD_SPACES || idx >= LCD_SCROLL_PAD_SPACES + len) {
      dest[i] = ' ';
    } else {
      dest[i] = src[idx - LCD_SCROLL_PAD_SPACES];
    }
  }

  dest[16] = '\0';
}

// aici actualizez scroll-ul din starea de standby

void updateOffScroll() {
  unsigned long now = millis();

  if (lcdScrollLastMillis == 0 || now - lcdScrollLastMillis >= LCD_SCROLL_INTERVAL_MS) {
    lcdScrollLastMillis = now;

    if (lcdScrollMaxOffset > 0) {
      if (lcdScrollHold > 0) {
        lcdScrollHold--;
      } else if (lcdScrollDir > 0) {
        if (lcdScrollOffset < lcdScrollMaxOffset) {
          lcdScrollOffset++;
        } else {
          lcdScrollDir = -1;
          lcdScrollHold = LCD_SCROLL_HOLD_STEPS;
        }
      } else {
        if (lcdScrollOffset > 0) {
          lcdScrollOffset--;
        } else {
          lcdScrollDir = 1;
          lcdScrollHold = LCD_SCROLL_HOLD_STEPS;
        }
      }
    }
  }

  char line1[17];
  char line2[17];

  buildScrollLine(OFF_SCROLL_LINE1, lcdScrollOffset, line1);
  makeFixedLine(OFF_SCROLL_LINE2, line2);
  showLCD(line1, line2);
}

// aici verific daca ritmul apasarilor este destul de apropiat de model

bool isTempoWithinTolerance(unsigned long deltaMs, unsigned long targetMs) {
  unsigned long tolerance = (unsigned long)(targetMs * MEMORY_TEMPO_TOLERANCE);

  if (tolerance < MEMORY_MIN_TOLERANCE_MS) {
    tolerance = MEMORY_MIN_TOLERANCE_MS;
  }

  unsigned long minDelta = 0;

  if (targetMs > tolerance) {
    minDelta = targetMs - tolerance;
  }

  unsigned long maxDelta = targetMs + tolerance;
  return deltaMs >= minDelta && deltaMs <= maxDelta;
}

// aici aprind led-ul rgb

void setRGB(bool r, bool g, bool b) {
  // folosesc led rgb cu catod comun
  // pun high ca sa aprind culoarea si low ca sa o sting
  digitalWrite(LED_R_PIN, r ? HIGH : LOW);
  digitalWrite(LED_G_PIN, g ? HIGH : LOW);
  digitalWrite(LED_B_PIN, b ? HIGH : LOW);
}

// aici fac un beep simplu

void beep(uint16_t freq, uint16_t durationMs) {
  tone(BUZZER_PIN, freq, durationMs);
  delay(durationMs + 20);
  noTone(BUZZER_PIN);
}

// aici fac sunetul de succes

void successSound() {
  const uint16_t notes[] = {523, 659, 784, 1047, 0, 784, 1047};
  const uint16_t durs[] = {120, 120, 140, 220, 90, 160, 260};
  const uint8_t len = sizeof(notes) / sizeof(notes[0]);

  for (uint8_t i = 0; i < len; i++) {
    if (notes[i] == 0) {
      noTone(BUZZER_PIN);
      delay(durs[i]);
    } else {
      tone(BUZZER_PIN, notes[i], durs[i]);
      delay(durs[i] + 30);
    }
  }

  noTone(BUZZER_PIN);
}

// aici fac sunetul de greseala

void errorSound() {
  beep(300, 160);
  beep(220, 220);
}

// aici fac alarma pentru boom

void updateBoomAlarm() {
  if (millis() - lastBoomToneMillis >= 400) {
    lastBoomToneMillis = millis();

    if (boomToneToggle) {
      tone(BUZZER_PIN, 700, 350);
    } else {
      tone(BUZZER_PIN, 1100, 350);
    }

    boomToneToggle = !boomToneToggle;
  }
}

// aici scriu intr-un registru din mpu6050

bool writeMPU(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(0x68);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// aici initializez mpu6050 si verific daca raspunde corect

bool initMPU() {
  Wire.beginTransmission(0x68);
  Wire.write(0x75);

  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  if (Wire.requestFrom((uint8_t)0x68, (uint8_t)1) != 1) {
    return false;
  }

  uint8_t whoAmI = Wire.read();

  if (whoAmI != 0x68) {
    return false;
  }

  if (!writeMPU(0x6B, 0x00)) {
    return false;
  }

  delay(40);

  writeMPU(0x1C, 0x00);
  writeMPU(0x1B, 0x00);

  return true;
}

// aici citesc valorile brute de acceleratie din mpu6050

bool readMPUAccel(int16_t &ax, int16_t &ay, int16_t &az) {
  Wire.beginTransmission(0x68);
  Wire.write(0x3B);

  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  if (Wire.requestFrom((uint8_t)0x68, (uint8_t)6, (uint8_t)true) != 6) {
    return false;
  }

  ax = (int16_t)((Wire.read() << 8) | Wire.read());
  ay = (int16_t)((Wire.read() << 8) | Wire.read());
  az = (int16_t)((Wire.read() << 8) | Wire.read());

  return true;
}

// aici astept switch-ul si tin jocul in standby

void handleWaitSwitch() {
  updateOffScroll();

  unsigned long now = millis();

  if (lastOffBlinkMillis == 0 || now - lastOffBlinkMillis >= OFF_BLINK_INTERVAL_MS) {
    lastOffBlinkMillis = now;
    offBlinkOn = !offBlinkOn;
    setRGB(offBlinkOn, false, false);
  }

  if (isSwitchOn()) {
    beep(1000, 100);
    setState(STATE_ARMED);
  }
}

// aici tin bomba armata 2 secunde inainte sa inceapa jocul

void handleArmed() {
  if (millis() - stateStartMillis >= 2000) {
    setState(STATE_MEMORY);
  }
}

// aici pregatesc o runda noua pentru mini-jocul de memorie

void startMemoryRound() {
  if (!memoryPatternReady) {
    targetTaps = (uint8_t)random(MEMORY_MIN_TAPS, MEMORY_MAX_TAPS + 1);

    for (uint8_t i = 0; i < targetTaps; i++) {
      memoryBeeps[i] = (uint16_t)random(MEMORY_BEEP_MIN_MS, MEMORY_BEEP_MAX_MS + 1);
    }

    for (uint8_t i = 0; i + 1 < targetTaps; i++) {
      memoryIntervals[i] = (uint16_t)random(
        MEMORY_INTERVAL_MIN_MS,
        MEMORY_INTERVAL_MAX_MS + 1
      );
    }

    memoryPatternReady = true;
  }

  userTaps = 0;

  char line1[17];
  char line2[17];

  snprintf(line1, sizeof(line1), "RHYTHM T:%3d", timeForLCD());
  snprintf(
    line2,
    sizeof(line2),
    "ROUND %d/%d",
    memoryRoundIndex + 1,
    MEMORY_ROUNDS
  );

  showLCD(line1, line2, true);

  delay(400);

  for (uint8_t i = 0; i < targetTaps; i++) {
    tone(BUZZER_PIN, MEMORY_BEEP_FREQ, memoryBeeps[i]);

    if (i + 1 < targetTaps) {
      delay(memoryIntervals[i]);
    } else {
      delay(MEMORY_INTERVAL_MIN_MS);
    }
  }

  userTaps = 0;
  lastTouchState = digitalRead(TOUCH_PIN) == HIGH;
  lastTouchMillis = millis();
  memoryInputStartMillis = millis();
  memoryFirstTapMillis = 0;
  memoryLastTapMillis = 0;

  snprintf(line1, sizeof(line1), "RHYTHM T:%3d", timeForLCD());
  snprintf(line2, sizeof(line2), "REPEAT %d", targetTaps);
  showLCD(line1, line2, true);
}

// aici verific apasarile de pe touch pentru mini-jocul de memorie

void handleMemory() {
  bool touchNow = digitalRead(TOUCH_PIN) == HIGH;
  unsigned long now = millis();

  char line1[17];
  char line2[17];

  snprintf(line1, sizeof(line1), "RHYTHM T:%3d", timeForLCD());

  if (touchNow && !lastTouchState && now - lastTouchMillis >= TOUCH_DEBOUNCE_MS) {
    lastTouchMillis = now;

    if (userTaps > 0 && memoryLastTapMillis > 0) {
      unsigned long delta = now - memoryLastTapMillis;
      uint8_t intervalIndex = userTaps - 1;

      if (intervalIndex >= targetTaps - 1) {
        memoryErrorAndReplay();
        return;
      }

      if (!isTempoWithinTolerance(delta, memoryIntervals[intervalIndex])) {
        memoryErrorAndReplay();
        return;
      }
    }

    memoryLastTapMillis = now;
    userTaps++;

    if (userTaps == 1) {
      memoryFirstTapMillis = now;
    }

    beep(1300, 45);

    snprintf(line2, sizeof(line2), "HITS:%d/%d", userTaps, targetTaps);
    showLCD(line1, line2);

    if (userTaps > targetTaps) {
      memoryErrorAndReplay();
      return;
    }
  }

  lastTouchState = touchNow;

  if (userTaps == targetTaps && memoryLastTapMillis > 0) {
    if (targetTaps > 1 && memoryFirstTapMillis > 0) {
      unsigned long totalDelta = memoryLastTapMillis - memoryFirstTapMillis;
      unsigned long expectedTotal = 0;

      for (uint8_t i = 0; i + 1 < targetTaps; i++) {
        expectedTotal += memoryIntervals[i];
      }

      if (!isTempoWithinTolerance(totalDelta, expectedTotal)) {
        memoryErrorAndReplay();
        return;
      }
    }

    if (now - memoryLastTapMillis >= MEMORY_CONFIRM_MS) {
      memoryRoundSuccess();
      return;
    }
  }

  if (userTaps < targetTaps && now - memoryInputStartMillis >= MEMORY_INPUT_TIMEOUT_MS) {
    memoryErrorAndReplay();
    return;
  }

  snprintf(line2, sizeof(line2), "HITS:%d/%d", userTaps, targetTaps);
  showLCD(line1, line2);
}

// aici trec la runda urmatoare daca am repetat bine ritmul

void memoryRoundSuccess() {
  beep(1500, 100);

  memoryRoundIndex++;
  memoryPatternReady = false;

  if (memoryRoundIndex >= MEMORY_ROUNDS) {
    setState(STATE_TEMP);
    return;
  }

  showLCD("NICE RHYTHM", "NEXT ROUND", true);
  delay(700);
  startMemoryRound();
}

// aici penalizez si reiau runda daca am gresit ritmul

void memoryErrorAndReplay() {
  applySpeedPenalty();
  errorSound();
  showLCD("WRONG TEMPO", "TRY AGAIN", true);
  delay(900);
  startMemoryRound();
}

// aici verific temperatura si umiditatea

void handleTemp() {
  unsigned long now = millis();

  if (lastDHTReadMillis != 0 && now - lastDHTReadMillis < DHT_READ_INTERVAL_MS) {
    return;
  }

  lastDHTReadMillis = now;

  float currentTemp = dht.readTemperature();
  float currentHumidity = dht.readHumidity();

  if (isnan(currentTemp) || isnan(currentHumidity)) {
    showLCD("DHT ERROR", "CHECK SENSOR");
    return;
  }

  if (!tempStarted) {
    startTemperature = currentTemp;
    startHumidity = currentHumidity;
    tempStarted = true;

    char line1[17];
    char line2[17];

    snprintf(line1, sizeof(line1), "SENSE T:%3d", timeForLCD());
    snprintf(
      line2,
      sizeof(line2),
      "S:%d H:%d",
      roundTemp(startTemperature),
      roundTemp(startHumidity)
    );

    showLCD(line1, line2, true);
    return;
  }

  char line1[17];
  char line2[17];

  snprintf(line1, sizeof(line1), "SENSE T:%3d", timeForLCD());
  snprintf(
    line2,
    sizeof(line2),
    "T:%d H:%d",
    roundTemp(currentTemp),
    roundTemp(currentHumidity)
  );

  showLCD(line1, line2);

  float tempDelta = fabs(currentTemp - startTemperature);
  float humidityDelta = fabs(currentHumidity - startHumidity);

  if (tempDelta >= TEMP_NEEDED_DELTA || humidityDelta >= HUMIDITY_NEEDED_DELTA) {
    beep(1500, 160);
    setState(STATE_TOUCH_HOLD);
  }
}

// aici verific daca tin apasat pe touch timp de 3 secunde

void handleTouchHold() {
  unsigned long now = millis();
  bool touchNow = digitalRead(TOUCH_PIN) == HIGH;

  if (touchNow) {
    lastTouchReleaseMillis = now;

    if (touchHoldStartMillis == 0) {
      touchHoldStartMillis = now;
      lastTouchSecondShown = -1;
    }

    unsigned long heldMs = now - touchHoldStartMillis;
    int heldSeconds = (int)(heldMs / 1000UL);

    if (heldSeconds > 3) {
      heldSeconds = 3;
    }

    if (heldSeconds != lastTouchSecondShown) {
      lastTouchSecondShown = heldSeconds;

      char line2[17];
      snprintf(line2, sizeof(line2), "HOLD: %d/3", heldSeconds);
      showLCD("TOUCH HOLD", line2);
    }

    if (heldMs >= TOUCH_HOLD_TIME_MS) {
      beep(1400, 120);
      setState(STATE_SHAKE);
    }

    return;
  }

  if (touchHoldStartMillis != 0 && now - lastTouchReleaseMillis > TOUCH_RELEASE_GRACE_MS) {
    touchHoldStartMillis = 0;
    lastTouchSecondShown = -1;
    showLCD("RELEASED", "TRY AGAIN", true);
  }
}

// aici afisez codul final pentru cateva secunde

void handleShowCode() {
  char line1[17];

  snprintf(line1, sizeof(line1), "FINAL CODE T:%3d", timeForLCD());
  showLCD(line1, FINAL_CODE);

  if (millis() - stateStartMillis >= 5000) {
    setState(STATE_ENTER_CODE);
  }
}

// aici sterg codul introdus

void resetCodeInput() {
  codeInputLen = 0;

  for (uint8_t i = 0; i <= FINAL_CODE_LEN; i++) {
    codeInput[i] = '\0';
  }
}

// aici actualizez afisarea codului introdus

void updateCodeDisplay() {
  char line1[17];
  char line2[17];

  snprintf(line1, sizeof(line1), "ENTER CODE T:%3d", timeForLCD());

  uint8_t pos = 0;

  for (uint8_t i = 0; i < FINAL_CODE_LEN; i++) {
    if (i < codeInputLen) {
      line2[pos++] = '*';
    } else {
      line2[pos++] = '_';
    }

    if (i < FINAL_CODE_LEN - 1) {
      line2[pos++] = ' ';
    }
  }

  line2[pos] = '\0';

  showLCD(line1, line2);
}

// aici citesc keypad-ul si verific codul final

void handleEnterCode() {
  updateCodeDisplay();

  char key = keypad.getKey();

  if (!key) {
    return;
  }

  if (key == '*') {
    resetCodeInput();
    beep(900, 80);
    updateCodeDisplay();
    return;
  }

  if (key == '#') {
    // ignor tasta diez pentru ca verific automat codul cand are toate cifrele
    beep(600, 60);
    return;
  }

  if (key >= '0' && key <= '9') {
    if (codeInputLen < FINAL_CODE_LEN) {
      codeInput[codeInputLen] = key;
      codeInputLen++;
      codeInput[codeInputLen] = '\0';

      beep(1200, 60);
      updateCodeDisplay();

      if (codeInputLen == FINAL_CODE_LEN) {
        checkFinalCode();
      }
    }
  }
}

// aici compar codul introdus cu codul corect

void checkFinalCode() {
  if (strcmp(codeInput, FINAL_CODE) == 0) {
    setState(STATE_DEFUSED);
    return;
  }

  applySpeedPenalty();

  errorSound();
  showLCD("WRONG CODE", "SPEED UP", true);
  delay(1000);

  if (getRemainingSeconds() <= 0) {
    setState(STATE_BOOM);
    return;
  }

  resetCodeInput();
  updateCodeDisplay();
}

// aici rulez starea de boom

void handleBoom() {
  setRGB(true, false, false);
  showLCD("BOOM", "GAME OVER");
  updateBoomAlarm();
}

// aici rotunjesc valorile citite de la dht

int roundTemp(float value) {
  if (value >= 0) {
    return (int)(value + 0.5);
  }

  return (int)(value - 0.5);
}

// aici verific miscarile bruste pentru mini-jocul de shake

void handleShake() {
  unsigned long now = millis();

  if (now - lastMPUReadMillis < MPU_READ_INTERVAL_MS) {
    return;
  }

  lastMPUReadMillis = now;

  if (!mpuReady) {
    mpuReady = initMPU();

    if (!mpuReady) {
      showLCD("MPU RECOVERING", "PLEASE WAIT");
      return;
    }
  }

  int16_t ax = 0;
  int16_t ay = 0;
  int16_t az = 0;

  if (!readMPUAccel(ax, ay, az)) {
    mpuFailCount++;

    if (mpuFailCount >= MPU_MAX_FAILS) {
      mpuReady = false;
      mpuFailCount = 0;
      zeroReadCount = 0;
      hasLastAccel = false;
      showLCD("MPU RECOVERING", "PLEASE WAIT");
    }

    return;
  }

  if (ax == 0 && ay == 0 && az == 0) {
    zeroReadCount++;

    if (zeroReadCount >= MPU_MAX_ZERO_READS) {
      mpuReady = false;
      mpuFailCount = 0;
      zeroReadCount = 0;
      hasLastAccel = false;
      showLCD("MPU RECOVERING", "PLEASE WAIT");
    }

    return;
  }

  mpuFailCount = 0;
  zeroReadCount = 0;

  if (!hasLastAccel) {
    lastAX = ax;
    lastAY = ay;
    lastAZ = az;
    hasLastAccel = true;
    return;
  }

  long diff = labs((long)ax - lastAX) +
              labs((long)ay - lastAY) +
              labs((long)az - lastAZ);

  lastAX = ax;
  lastAY = ay;
  lastAZ = az;

  if (diff > SHAKE_THRESHOLD && now - lastShakeMillis >= SHAKE_COOLDOWN_MS) {
    lastShakeMillis = now;

    if (shakeCount < REQUIRED_SHAKES) {
      shakeCount++;
    }

    if (shakeCount != lastShakeShown) {
      lastShakeShown = shakeCount;

      char line2[17];
      snprintf(line2, sizeof(line2), "COUNT: %d/%d", shakeCount, REQUIRED_SHAKES);
      showLCD("SHAKE DEVICE", line2);
    }

    if (shakeCount >= REQUIRED_SHAKES) {
      beep(1500, 120);
      setState(STATE_SHOW_CODE);
    }
  }
}
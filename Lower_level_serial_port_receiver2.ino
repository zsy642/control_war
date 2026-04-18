#include <Adafruit_PWMServoDriver.h>


#include <Wire.h>


// ==========================================
// DEBUG MODE SWITCH
#define DEBUG_MODE 
// ==========================================

#ifdef DEBUG_MODE
  #define DEBUG_STR(x)         Serial.print(F(x))
  #define DEBUG_STRLN(x)       Serial.println(F(x))
  #define DEBUG_VAR(x, ...)    Serial.print(x, ##__VA_ARGS__)
  #define DEBUG_VARLN(x, ...)  Serial.println(x, ##__VA_ARGS__)
#else
  #define DEBUG_STR(x)
  #define DEBUG_STRLN(x)
  #define DEBUG_VAR(x, ...)
  #define DEBUG_VARLN(x, ...)
#endif

// Initialize PCA9685 at default I2C address 0x40
Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(0x40);

// PCA9685 Servo Channels
const uint8_t CHANNEL_X = 0; // Pan
const uint8_t CHANNEL_Y = 1; // Tilt
const uint8_t CHANNEL_F = 2; // Fire (SG90)
const int PIN_LED = 13;      // Onboard LED

// Hardware limits & settings
const int MIN_X_ANGLE = 10, MAX_X_ANGLE = 170;
const int MIN_Y_ANGLE = 0, MAX_Y_ANGLE = 30;
const int SERVO_MIN_US = 500, SERVO_MAX_US = 2500;
const int SG90_REST_US = 1500, SG90_FIRE_US = 1000;

const unsigned long SMOOTH_INTERVAL_MS = 15;
const int STEP_MICROSECONDS = 15;

int currentUsX = 1500, targetUsX = 1500;
int currentUsY = 500, targetUsY = 500;
unsigned long lastSmoothTime = 0;

const unsigned long TIMEOUT_MS = 500; 
unsigned long lastValidMsgTime = 0;
bool isWatchdogActive = true; 

// FSM State Variables
enum ParseState { WAIT_SOF, READ_PAYLOAD, READ_CHECKSUM, WAIT_EOF };
ParseState currentState = WAIT_SOF;
const uint8_t PAYLOAD_LEN = 14; 
char payloadBuf[PAYLOAD_LEN + 1]; 
uint8_t payloadIdx = 0;
char checksumBuf[3]; 
uint8_t checksumIdx = 0;

void setup() {
    Serial.begin(115200);
    
    // Initialize PCA9685
    pwm.begin();
    // Standard oscillator frequency for Adafruit PCA9685
    pwm.setOscillatorFrequency(27000000); 
    // Analog servos run at ~50 Hz updates
    pwm.setPWMFreq(50);  
    
    pinMode(PIN_LED, OUTPUT);

    // Initial position
    pwm.writeMicroseconds(CHANNEL_X, currentUsX);
    pwm.writeMicroseconds(CHANNEL_Y, currentUsY);
    resetToSafeState();
    
    DEBUG_STRLN("System Ready. V3.0 PCA9685 Active.");
}

void loop() {
    while (Serial.available() > 0) processSerialChar(Serial.read());
    updateServosSmoothly();
    checkWatchdog();
}

void updateServosSmoothly() {
    if (millis() - lastSmoothTime >= SMOOTH_INTERVAL_MS) {
        lastSmoothTime = millis();
        bool isMoving = false;

        // X-Axis Smooth Interpolation
        if (currentUsX != targetUsX) {
            if (currentUsX < targetUsX) currentUsX = min(currentUsX + STEP_MICROSECONDS, targetUsX);
            else currentUsX = max(currentUsX - STEP_MICROSECONDS, targetUsX);
            pwm.writeMicroseconds(CHANNEL_X, currentUsX);
            isMoving = true;
        }

        // Y-Axis Smooth Interpolation
        if (currentUsY != targetUsY) {
            if (currentUsY < targetUsY) currentUsY = min(currentUsY + STEP_MICROSECONDS, targetUsY);
            else currentUsY = max(currentUsY - STEP_MICROSECONDS, targetUsY);
            pwm.writeMicroseconds(CHANNEL_Y, currentUsY);
            isMoving = true;
        }

        if (isMoving) {
            DEBUG_STR("TRACE:"); DEBUG_VAR(currentUsX);
            DEBUG_STR(","); DEBUG_VARLN(currentUsY);
        }
    }
}

void processSerialChar(char c) {
    switch (currentState) {
        case WAIT_SOF:
            if (c == '$') { currentState = READ_PAYLOAD; payloadIdx = 0; checksumIdx = 0; }
            break;
        case READ_PAYLOAD:
            if (c == '*') {
                if (payloadIdx == PAYLOAD_LEN) { payloadBuf[payloadIdx] = '\0'; currentState = READ_CHECKSUM; }
                else resetParser();
            } else {
                if (payloadIdx < PAYLOAD_LEN) payloadBuf[payloadIdx++] = c;
                else resetParser();
            }
            break;
        case READ_CHECKSUM:
            if (checksumIdx < 2) checksumBuf[checksumIdx++] = c;
            if (checksumIdx == 2) { checksumBuf[2] = '\0'; currentState = WAIT_EOF; }
            break;
        case WAIT_EOF:
            if (c == '\n') { validateAndExecute(); resetParser(); }
            else if (c != '\r') resetParser();
            break;
    }
}

void resetParser() { currentState = WAIT_SOF; }

void validateAndExecute() {
    uint8_t localChecksum = 0;
    for (int i = 0; i < PAYLOAD_LEN; i++) localChecksum ^= payloadBuf[i];
    uint8_t receivedChecksum = (uint8_t)strtol(checksumBuf, NULL, 16);

    if (localChecksum != receivedChecksum) {
        DEBUG_STR("ERR: Checksum failed. Expected: ");
        DEBUG_VARLN(localChecksum, HEX);
        return; 
    }

    int targetAngleX = atoi(payloadBuf + 1);
    int targetAngleY = atoi(payloadBuf + 5);
    int targetF = payloadBuf[9] - '0';
    int targetL = payloadBuf[11] - '0';

    targetUsX = map(constrain(targetAngleX, MIN_X_ANGLE, MAX_X_ANGLE), 0, 180, SERVO_MIN_US, SERVO_MAX_US);
    targetUsY = map(constrain(targetAngleY, MIN_Y_ANGLE, MAX_Y_ANGLE), 0, 180, SERVO_MIN_US, SERVO_MAX_US);

    // Instant trigger for weapon
    pwm.writeMicroseconds(CHANNEL_F, targetF == 1 ? SG90_FIRE_US : SG90_REST_US);
    digitalWrite(PIN_LED, targetL == 1 ? HIGH : LOW);

    lastValidMsgTime = millis();
    isWatchdogActive = false;
    
    DEBUG_STR("DEBUG -> New Target - X:"); DEBUG_VAR(targetAngleX);
    DEBUG_STR(" Y:"); DEBUG_VAR(targetAngleY);
    DEBUG_STRLN(" OK"); 
}

void checkWatchdog() {
    if (!isWatchdogActive && (millis() - lastValidMsgTime > TIMEOUT_MS)) {
        resetToSafeState();
        isWatchdogActive = true; 
        DEBUG_STRLN("WARN: Watchdog Timeout! Fire Control Locked.");
    }
}

void resetToSafeState() {
    pwm.writeMicroseconds(CHANNEL_F, SG90_REST_US);
    digitalWrite(PIN_LED, LOW);
}

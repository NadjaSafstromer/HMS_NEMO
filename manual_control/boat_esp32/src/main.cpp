
/*
#include <Arduino.h>

void setup() {
    Serial.begin(115200);
    pinMode(5, OUTPUT);
}

void loop() {
    digitalWrite(5, HIGH);
    delayMicroseconds(1500);

    digitalWrite(5, LOW);
    delayMicroseconds(18500);

    static unsigned long lastPrint = 0;

    if (millis() - lastPrint >= 1000) {
        lastPrint = millis();
        Serial.println("GPIO5 PWM test running");
    }
}
*/

#include <Arduino.h>
#include "motor_command.h"
#include "motor_mix.h"
#include "motor_pwm.h"

HardwareSerial setebos(1);

ManualController controller;
MotorMixer mixer;

uint8_t buffer[256];
size_t bufferIndex = 0;

// Motor power configuration
const int REAR_START = 100;
const int REAR_STEP = 20;
const int REAR_MAX = 300;

const int BOW_START = 10;
const int BOW_STEP = 10;
const int BOW_MAX = 100;

const unsigned long STEP_INTERVAL = 1000;
// Deceleration configuration
const int REAR_DECEL_STEP = 20;
const int BOW_DECEL_STEP = 10;
const unsigned long DECEL_INTERVAL = 200;

bool rampingDown = false;
// Direction change configuration
const unsigned long NEUTRAL_DELAY = 500;

// Direction change state
char pendingKey = 'x';
bool directionChangeActive = false;
bool waitingForNeutral = false;
unsigned long neutralStartTime = 0;
const unsigned long PENDING_COMMAND_TIMEOUT = 250;
unsigned long lastPendingCommandTime = 0;

// Current motor power
int rearPower = REAR_START;
int bowPower = BOW_START;

char activeKey = 'x';
bool commandActive = false;
unsigned long lastStepTime = 0;

// Communication safety
// Temporary timeout for stationary bench testing.
// Restore to 500 ms before operational testing.
const unsigned long COMMAND_TIMEOUT = 5000;
unsigned long lastCommandTime = 0;
bool failsafeActive = true;

// Status feedback configuration
const unsigned long STATUS_INTERVAL = 500;
unsigned long lastStatusTime = 0;

// Latest received and applied commands
char lastReceivedKey = '-';
char appliedKey = 'x';

// Latest requested PWM outputs
int pwmRearLeft = 1500;
int pwmRearRight = 1500;
int pwmBowLeft = 1500;
int pwmBowRight = 1500;

// Send status feedback to the Land ESP32
void sendStatus() {
    char message[100];

    int messageLength = snprintf(
        message,
        sizeof(message),
        "STATUS,%c,%c,%d,%d,%d,%d,%d",
        lastReceivedKey,
        appliedKey,
        failsafeActive ? 1 : 0,
        pwmRearLeft,
        pwmRearRight,
        pwmBowLeft,
        pwmBowRight
    );

    if (messageLength <= 0 ||
        messageLength >= sizeof(message)) {
        return;
    }

    uint8_t packet[105];

    // Thyone-I broadcast request
    packet[0] = 0x02;
    packet[1] = 0x06;
    packet[2] = messageLength & 0xFF;
    packet[3] = (messageLength >> 8) & 0xFF;

    memcpy(&packet[4], message, messageLength);

    // Calculate checksum
    uint8_t checksum = 0;

    for (int i = 0; i < 4 + messageLength; i++) {
        checksum ^= packet[i];
    }

    packet[4 + messageLength] = checksum;

    size_t packetLength = 5 + messageLength;

    // Avoid waiting for space in the UART transmit buffer
    if (setebos.availableForWrite() >= packetLength) {
        setebos.write(packet, packetLength);
    }
}

// Calculate and display motor outputs
void updateMotors(char key) {
    MovementCommand command = controller.processInput(key);

    MotorOutput motors = mixer.calculate(
        command,
        rearPower,
        bowPower
    );

    // Send PWM signals to the motors
    setMotors(
        motors.rearLeft,
        motors.rearRight,
        motors.bowLeft,
        motors.bowRight
    );

    // Store the latest requested motor outputs
    appliedKey = key;

    pwmRearLeft = motors.rearLeft;
    pwmRearRight = motors.rearRight;
    pwmBowLeft = motors.bowLeft;
    pwmBowRight = motors.bowRight;

    Serial.println("--------------------");

    Serial.print("Command: ");
    Serial.println(key);

    Serial.print("Rear power: ");
    Serial.println(rearPower);

    Serial.print("Bow power: ");
    Serial.println(bowPower);

    Serial.print("Rear left:  ");
    Serial.println(motors.rearLeft);

    Serial.print("Rear right: ");
    Serial.println(motors.rearRight);

    Serial.print("Bow left:   ");
    Serial.println(motors.bowLeft);

    Serial.print("Bow right:  ");
    Serial.println(motors.bowRight);
}


// Handle received movement commands
void handleCommand(char key) {

    // Immediate stop
   if (key == 'x') {
        // Start neutral delay if motors were active
        if (commandActive) {
            waitingForNeutral = true;
            neutralStartTime = millis();
        }

        commandActive = false;
        rampingDown = false;
        directionChangeActive = false;

        pendingKey = 'x';
        activeKey = 'x';

        rearPower = REAR_START;
        bowPower = BOW_START;

        updateMotors('x');
        return;
    }

    // Gradual stop when movement key is released
    if (key == 'r') {

        // Cancel pending direction change
        directionChangeActive = false;
        pendingKey = 'x';

        if (waitingForNeutral) {
            pendingKey = 'x';

            Serial.println("Pending movement cancelled");

            return;
        }

        if (commandActive && !rampingDown) {
            rampingDown = true;
            lastStepTime = millis();

            Serial.println("Deceleration started");
        }

        return;
    }

    // Update requested direction during a direction change
    if (directionChangeActive || waitingForNeutral) {
        pendingKey = key;
        lastPendingCommandTime = millis();
        return;
    }

    // Request a direction change
    if (commandActive && key != activeKey) {
        pendingKey = key;
        lastPendingCommandTime = millis();
        directionChangeActive = true;

        if (!rampingDown) {
            rampingDown = true;
            lastStepTime = millis();
        }

        Serial.println("Direction change requested");
        return;
    }

    // Start a new movement
    if (!commandActive) {
        activeKey = key;
        commandActive = true;
        rampingDown = false;

        rearPower = REAR_START;
        bowPower = BOW_START;

        lastStepTime = millis();

        updateMotors(activeKey);
    }

    // Resume acceleration in the same direction
    else if (rampingDown) {
        rampingDown = false;
        lastStepTime = millis();

        Serial.println("Acceleration resumed");
    }
}


// Gradually increase motor power
void updateAcceleration() {

    if (!commandActive || failsafeActive || rampingDown) {
        return;
    }

    if (millis() - lastStepTime >= STEP_INTERVAL) {

        lastStepTime = millis();

        rearPower = min(
            rearPower + REAR_STEP,
            REAR_MAX
        );

        bowPower = min(
            bowPower + BOW_STEP,
            BOW_MAX
        );

        updateMotors(activeKey);
    }
}

void updateDeceleration() {

    if (!commandActive || !rampingDown || failsafeActive) {
        return;
    }

    if (millis() - lastStepTime >= DECEL_INTERVAL) {

        lastStepTime = millis();

        rearPower = max(rearPower - REAR_DECEL_STEP, 0);
        bowPower = max(bowPower - BOW_DECEL_STEP, 0);

        // Check if all motors have reached neutral
        if (rearPower == 0 && bowPower == 0) {

            if (directionChangeActive) {

                // Stop motors without clearing pending direction
                updateMotors('x');

                commandActive = false;
                rampingDown = false;
                activeKey = 'x';

                // Start neutral waiting period
                waitingForNeutral = true;
                neutralStartTime = millis();

                Serial.println("Neutral reached - waiting");
            }

            else {
                handleCommand('x');

                Serial.println("Deceleration completed");
            }
        }

        else {
            updateMotors(activeKey);
        }
    }
}

void updateDirectionChange() {

    if (!waitingForNeutral) {
        return;
    }

    if (millis() - neutralStartTime >= NEUTRAL_DELAY) {

        char nextKey = pendingKey;

        bool commandFresh =
            millis() - lastPendingCommandTime
            < PENDING_COMMAND_TIMEOUT;

        directionChangeActive = false;
        waitingForNeutral = false;
        pendingKey = 'x';

        if (!failsafeActive && commandFresh &&
            (nextKey == 'w' || nextKey == 's' ||
             nextKey == 'a' || nextKey == 'd')) {

            Serial.println("Direction change completed");

            handleCommand(nextKey);
        }

        else if (nextKey != 'x') {

            Serial.println(
                "Direction change cancelled - command expired"
            );
        }
    }
}

void checkCommunicationTimeout() {

    if (!failsafeActive &&
        millis() - lastCommandTime >= COMMAND_TIMEOUT) {

        failsafeActive = true;

        Serial.println("FAILSAFE: Communication lost!");

        handleCommand('x');
    }
}

// Process received radio packets
void processPacket(const uint8_t* packet, size_t length) {

    if (length < 11 || packet[1] != 0x84) {
        return;
    }

    size_t payloadLength = packet[2] | (packet[3] << 8);

    // Expect five metadata bytes and one command byte
    if (payloadLength != 6 || length != 11) {
        return;
    }

    // Verify checksum
    uint8_t checksum = 0;

    for (size_t i = 0; i < length - 1; i++) {
        checksum ^= packet[i];
    }

    if (checksum != packet[length - 1]) {
        return;
    }

    char key = packet[9];

    if (key == 'w' || key == 's' || key == 'a' ||
        key == 'd' || key == 'x' || key == 'r') {

        // Store the latest valid received command
        lastReceivedKey = key;
 
        // Check timeout before accepting a new command
        checkCommunicationTimeout();

        // Require STOP before enabling movement
        if (failsafeActive) {

            if (key != 'x') {
                Serial.println(
                    "Movement blocked - waiting for STOP"
                );
                return;
            }

            failsafeActive = false;
            Serial.println("Control enabled");
        }

        lastCommandTime = millis();

        handleCommand(key);
    }
}


void setup() {
    Serial.begin(115200);

    // Initialize PWM outputs
    if (!initPWM()) {
        Serial.println("ERROR: Motor initialization failed!");

        while (true) {
            delay(1000);
        }
    }

    // Allow ESC initialization
    delay(7000);

    // Initialize wireless communication
    setebos.begin(115200, SERIAL_8N1, 18, 17);

    delay(2000);

    Serial.println("HMS NEMO - BOAT READY");
    Serial.println("Motor PWM control enabled");

    handleCommand('x');
}


void loop() {
    // Communication failsafe
    checkCommunicationTimeout();

    // Receive radio data
    while (setebos.available()) {

        uint8_t b = setebos.read();

        if (bufferIndex == 0 && b != 0x02) {
            continue;
        }

        buffer[bufferIndex++] = b;

        if (bufferIndex >= 4) {

            size_t payloadLength =
                buffer[2] | (buffer[3] << 8);

            size_t totalLength = 4 + payloadLength + 1;

            if (totalLength > sizeof(buffer)) {
                bufferIndex = 0;
                continue;
            }

            if (bufferIndex == totalLength) {

                processPacket(buffer, totalLength);
                bufferIndex = 0;
            }
        }
    }

    // Communication failsafe
    checkCommunicationTimeout();

    // Update acceleration and deceleration
    updateAcceleration();
    updateDeceleration();
    updateDirectionChange();

    // Periodic status feedback
    if (millis() - lastStatusTime >= STATUS_INTERVAL) {
        lastStatusTime = millis();
        sendStatus();
    }

    static unsigned long lastPrint = 0;

    if (millis() - lastPrint >= 3000) {

        lastPrint = millis();

        Serial.println(
            "BOAT READY - Waiting for commands..."
        );
    }
}


/*
#include <Arduino.h>

HardwareSerial setebos(1);

uint8_t buffer[256];
size_t bufferIndex = 0;

void processPacket(const uint8_t* packet, size_t length) {
    if (length < 10 || packet[1] != 0x84) {
        return;
    }

    // Thyone-I: 4-byte header, 3-byte sender address,
    // 2-byte radio metadata, then application data.
    size_t payloadLength = packet[2] | (packet[3] << 8);

    if (payloadLength < 5) {
        return;
    }

    size_t messageLength = payloadLength - 5;

    Serial.print("Received: ");

    for (size_t i = 0; i < messageLength; i++) {
        Serial.write(packet[9 + i]);
    }

    Serial.println();
}

void setup() {
    Serial.begin(115200);
    setebos.begin(115200, SERIAL_8N1, 18, 17);

    delay(2000);
    Serial.println("HMS NEMO - BOAT READY");
}

void loop() {
    while (setebos.available()) {
        uint8_t b = setebos.read();

        if (bufferIndex == 0 && b != 0x02) {
            continue;
        }

        buffer[bufferIndex++] = b;

        if (bufferIndex >= 4) {
            size_t payloadLength =
                buffer[2] | (buffer[3] << 8);

            size_t totalLength = 4 + payloadLength + 1;

            if (totalLength > sizeof(buffer)) {
                bufferIndex = 0;
                continue;
            }

            if (bufferIndex == totalLength) {
                processPacket(buffer, totalLength);
                bufferIndex = 0;
            }
        }
    }
}
*/
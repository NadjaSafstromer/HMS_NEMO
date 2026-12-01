#include <Arduino.h>
#include "motor_command.h"
#include "motor_mix.h"

// Motor pins
const int REAR_LEFT_PIN = 4;
const int REAR_RIGHT_PIN = 5;
const int BOW_LEFT_PIN = 11;
const int BOW_RIGHT_PIN = 13;

// LEDC channels
const int REAR_LEFT_CHANNEL = 0;
const int REAR_RIGHT_CHANNEL = 1;
const int BOW_LEFT_CHANNEL = 2;
const int BOW_RIGHT_CHANNEL = 3;

// PWM configuration
const int PWM_FREQUENCY = 50;
const int PWM_RESOLUTION = 14;

const int PWM_MIN = 1200;
const int PWM_MAX = 1800;
const int PWM_NEUTRAL = 1500;

// Controller and mixer
ManualController controller;
MotorMixer mixer;

// Motor power configuration
const int REAR_START_POWER = 100;
const int BOW_START_POWER = 100;

const int REAR_STEP = 20;
const int BOW_STEP = 20;

const int REAR_MAX_POWER = 300;
const int BOW_MAX_POWER = 300;

// Timing
const unsigned long STEP_INTERVAL_MS = 1000;
const unsigned long TIMEOUT_MS = 1500;

// Current motor power
int rearPower = 0;
int bowPower = 0;

// Controller state
bool commandActive = false;
bool rampingDown = false;

char activeKey = 'x';

unsigned long lastStepTime = 0;
unsigned long lastCommandTime = 0;

bool pwmReady = false;


// Convert microseconds to LEDC duty cycle
uint32_t microsecondsToDuty(int microseconds)
{
    const uint32_t maxDuty = (1UL << PWM_RESOLUTION);

    return (uint32_t)microseconds *
           maxDuty *
           PWM_FREQUENCY /
           1000000UL;
}


// Send PWM signals to all motors
void setMotors(int RL, int RR, int BL, int B_R)
{
    RL = constrain(RL, PWM_MIN, PWM_MAX);
    RR = constrain(RR, PWM_MIN, PWM_MAX);
    BL = constrain(BL, PWM_MIN, PWM_MAX);
    B_R = constrain(B_R, PWM_MIN, PWM_MAX);

    ledcWriteChannel(
        REAR_LEFT_CHANNEL,
        microsecondsToDuty(RL));

    ledcWriteChannel(
        REAR_RIGHT_CHANNEL,
        microsecondsToDuty(RR));

    ledcWriteChannel(
        BOW_LEFT_CHANNEL,
        microsecondsToDuty(BL));

    ledcWriteChannel(
        BOW_RIGHT_CHANNEL,
        microsecondsToDuty(B_R));
}


// Set all motors to neutral
void stopMotors()
{
    setMotors(
        PWM_NEUTRAL,
        PWM_NEUTRAL,
        PWM_NEUTRAL,
        PWM_NEUTRAL);
}


// Immediate emergency stop
void emergencyStop()
{
    commandActive = false;
    rampingDown = false;

    rearPower = 0;
    bowPower = 0;

    activeKey = 'x';

    stopMotors();
}


// Gradually increase or decrease motor power
void updateMotorPower()
{
    unsigned long currentTime = millis();

    if (currentTime - lastStepTime < STEP_INTERVAL_MS)
    {
        return;
    }

    lastStepTime = currentTime;

    // Increase motor power while key is held
    if (commandActive)
    {
        rearPower = min(
            rearPower + REAR_STEP,
            REAR_MAX_POWER);

        bowPower = min(
            bowPower + BOW_STEP,
            BOW_MAX_POWER);
    }

    // Decrease motor power after key release
    else if (rampingDown)
    {
        rearPower = max(
            rearPower - REAR_STEP, 0);

        bowPower = max(
            bowPower - BOW_STEP, 0);

        if (rearPower == 0 && bowPower == 0)
        {
            rampingDown = false;
            activeKey = 'x';
        }
    }
}


// Handle commands received from Python
void handleCommand(String input)
{
    input.trim();
    input.toLowerCase();

    // Emergency stop
    if (input == "x")
    {
        emergencyStop();
        return;
    }

    // Key released
    if (input == "release")
    {
        commandActive = false;
        rampingDown = true;

        lastStepTime = millis();

        return;
    }

    // Individual motor commands
    if (
        input == "q" ||
        input == "a" ||
        input == "w" ||
        input == "s" ||
        input == "e" ||
        input == "d" ||
        input == "r" ||
        input == "f"
    )
    {
        char newKey = input.charAt(0);

        if (!commandActive || activeKey != newKey)
        {
            rearPower = REAR_START_POWER;
            bowPower = BOW_START_POWER;

            activeKey = newKey;

            lastStepTime = millis();
        }

        commandActive = true;
        rampingDown = false;

        return;
    }

    // Heartbeat from Python
    if (input == "h")
    {
        return;
    }

    // Invalid command
    emergencyStop();

    Serial.println("Invalid command");
}


// Setup
void setup()
{
    Serial.begin(9600);

    // Initialize LEDC channels
    bool ok1 = ledcAttachChannel(
        REAR_LEFT_PIN,
        PWM_FREQUENCY,
        PWM_RESOLUTION,
        REAR_LEFT_CHANNEL);

    bool ok2 = ledcAttachChannel(
        REAR_RIGHT_PIN,
        PWM_FREQUENCY,
        PWM_RESOLUTION,
        REAR_RIGHT_CHANNEL);

    bool ok3 = ledcAttachChannel(
        BOW_LEFT_PIN,
        PWM_FREQUENCY,
        PWM_RESOLUTION,
        BOW_LEFT_CHANNEL);

    bool ok4 = ledcAttachChannel(
        BOW_RIGHT_PIN,
        PWM_FREQUENCY,
        PWM_RESOLUTION,
        BOW_RIGHT_CHANNEL);

    // Check LEDC initialization
    if (!(ok1 && ok2 && ok3 && ok4))
    {
        Serial.println(
            "ERROR: LEDC initialization failed!");

        return;
    }

    pwmReady = true;

    // Send neutral PWM during ESC arming
    stopMotors();

    delay(7000);

    lastCommandTime = millis();
    lastStepTime = millis();

    // Print controller instructions
    Serial.println(
        "HMS NEMO Individual Motor Controller Ready!");

    Serial.println("Q = Rear Left Forward");
    Serial.println("A = Rear Left Reverse");

    Serial.println("W = Rear Right Forward");
    Serial.println("S = Rear Right Reverse");

    Serial.println("E = Bow Left Forward");
    Serial.println("D = Bow Left Reverse");

    Serial.println("R = Bow Right Forward");
    Serial.println("F = Bow Right Reverse");

    Serial.println("X = Emergency Stop");
}


// Main loop
void loop()
{
    if (!pwmReady)
    {
        return;
    }

    // Receive commands
    if (Serial.available() > 0)
    {
        String input = Serial.readStringUntil('\n');

        handleCommand(input);

        lastCommandTime = millis();
    }

    // Communication safety timeout
    if (millis() - lastCommandTime > TIMEOUT_MS)
    {
        emergencyStop();
        return;
    }

    // Update motor power
    updateMotorPower();

    // Process individual motor command
    MovementCommand command =
        controller.processInput(activeKey);

    // Calculate PWM outputs
    MotorOutput motors = mixer.calculate(
        command,
        rearPower,
        bowPower);

    // Send PWM signals
    setMotors(
        motors.rearLeft,
        motors.rearRight,
        motors.bowLeft,
        motors.bowRight);
}
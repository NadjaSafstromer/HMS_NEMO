#include <Arduino.h>

#include "motor_command.h"
#include "motor_mix.h"
#include "motor_pwm.h"
#include "motor_calibrate.h"

HardwareSerial setebos(1);

ManualController controller;
MotorMixer mixer;

const float BOAT_MASS = 40.0f; // kg

// Maximum requested force per motor [N]
const float MAX_FORWARD_FORCE = 24.23f;
const float MAX_REVERSE_FORCE = 24.35f;
const float MAX_ROTATION_FORCE = 10.0f;

const float ACCELERATION_RATE = 2.0f;
const float DECELERATION_RATE = 10.0f;

const float START_FORCE = 4.0f;

const unsigned long NEUTRAL_DELAY = 500;

const unsigned long MOTOR_UPDATE_INTERVAL = 20;


uint8_t buffer[256];
size_t bufferIndex = 0;

const unsigned long PACKET_TIMEOUT = 100;
unsigned long lastByteTime = 0;


const unsigned long COMMAND_TIMEOUT = 500;
const unsigned long MOVEMENT_TIMEOUT = 500;

unsigned long lastCommandTime = 0;
unsigned long lastMovementTime = 0;

bool failsafeActive = true;

const unsigned long STATUS_INTERVAL = 500;
unsigned long lastStatusTime = 0;

char lastReceivedKey = '-';
char appliedKey = 'x';
char requestedKey = 'x';


float currentLeftForce = 0.0f;
float currentRightForce = 0.0f;

float targetLeftForce = 0.0f;
float targetRightForce = 0.0f;

int pwmRearLeft = 1500;
int pwmRearRight = 1500;

unsigned long lastMotorUpdate = 0;

bool directionChangeActive = false;
bool neutralWaiting = false;

unsigned long neutralStartTime = 0;



void stopAllMotors()
{
    currentLeftForce = 0.0f;
    currentRightForce = 0.0f;

    targetLeftForce = 0.0f;
    targetRightForce = 0.0f;

    pwmRearLeft = 1500;
    pwmRearRight = 1500;

    requestedKey = 'x';
    appliedKey = 'x';

    directionChangeActive = false;
    neutralWaiting = false;

    stopMotors();
}



void activateFailsafe()
{
    failsafeActive = true;

    stopAllMotors();

    Serial.println("FAILSAFE: Motors stopped");
}


void checkCommunicationTimeout()
{
    if (failsafeActive)
    {
        return;
    }

    unsigned long now = millis();

    if (now - lastCommandTime >= COMMAND_TIMEOUT)
    {
        activateFailsafe();
        return;
    }

    if (requestedKey != 'x' &&
        now - lastMovementTime >= MOVEMENT_TIMEOUT)
    {
        activateFailsafe();
    }
}


float rampForce(
    float current,
    float target,
    float deltaTime)
{
    if (fabsf(current - target) < 0.001f)
    {
        return target;
    }

    if (current * target < 0.0f)
    {
        target = 0.0f;
    }

    bool increasing =
        fabsf(target) > fabsf(current);

    float rate = increasing
        ? ACCELERATION_RATE
        : DECELERATION_RATE;

    float step = rate * deltaTime;

    if (current < target)
    {
        return fminf(
            current + step,
            target
        );
    }

    return fmaxf(
        current - step,
        target
    );
}


bool requiresDirectionChange(
    float current,
    float target)
{
    return current * target < 0.0f;
}


void calculateTargetForces()
{
    MovementCommand command =
        controller.processInput(requestedKey);

    MotorOutput output = mixer.calculate(
        command,
        MAX_FORWARD_FORCE,
        MAX_REVERSE_FORCE,
        MAX_ROTATION_FORCE
    );

    targetLeftForce = output.rearLeft;
    targetRightForce = output.rearRight;
}


void updateMotors()
{
    unsigned long now = millis();

    if (now - lastMotorUpdate <
        MOTOR_UPDATE_INTERVAL)
    {
        return;
    }

    float deltaTime =
        (now - lastMotorUpdate) / 1000.0f;

    lastMotorUpdate = now;

    // Prevent large ramping steps
    deltaTime = fminf(deltaTime, 0.05f);

    if (failsafeActive ||
        requestedKey == 'x')
    {
        stopAllMotors();
        return;
    }

    calculateTargetForces();

    // Detect direction reversal
    if (!directionChangeActive &&
        (
            requiresDirectionChange(
                currentLeftForce,
                targetLeftForce
            )
            ||
            requiresDirectionChange(
                currentRightForce,
                targetRightForce
            )
        ))
    {
        directionChangeActive = true;
        neutralWaiting = false;

        Serial.println(
            "Direction change requested"
        );
    }

    // Safe direction change
    if (directionChangeActive)
    {
        currentLeftForce = rampForce(
            currentLeftForce,
            0.0f,
            deltaTime
        );

        currentRightForce = rampForce(
            currentRightForce,
            0.0f,
            deltaTime
        );

        // Both motors reached neutral
        if (currentLeftForce == 0.0f &&
            currentRightForce == 0.0f)
        {
            if (!neutralWaiting)
            {
                neutralWaiting = true;
                neutralStartTime = now;
            }

            if (now - neutralStartTime >=
                NEUTRAL_DELAY)
            {
                directionChangeActive = false;
                neutralWaiting = false;
            }
        }
    }

    else
    {
        if (currentLeftForce == 0.0f &&
            targetLeftForce != 0.0f)
        {
            currentLeftForce = copysignf(
                fminf(
                    START_FORCE,
                    fabsf(targetLeftForce)
                ),
                targetLeftForce
            );
        }

        if (currentRightForce == 0.0f &&
            targetRightForce != 0.0f)
        {
            currentRightForce = copysignf(
                fminf(
                    START_FORCE,
                    fabsf(targetRightForce)
                ),
                targetRightForce
            );
        }

        currentLeftForce = rampForce(
            currentLeftForce,
            targetLeftForce,
            deltaTime
        );

        currentRightForce = rampForce(
            currentRightForce,
            targetRightForce,
            deltaTime
        );
    }

    pwmRearLeft =
        MotorCalibration::forceToPWM(
            MotorID::REAR_LEFT,
            currentLeftForce
        );

    pwmRearRight =
        MotorCalibration::forceToPWM(
            MotorID::REAR_RIGHT,
            currentRightForce
        );

    // Apply PWM
    setMotors(
        pwmRearLeft,
        pwmRearRight
    );

    if (currentLeftForce == 0.0f &&
        currentRightForce == 0.0f)
    {
        appliedKey = 'x';
    }
    else if (directionChangeActive ||
             requestedKey == 'r')
    {
        appliedKey = 'r';
    }
    else
    {
        appliedKey = requestedKey;
    }
}



void handleCommand(String command)
{
    command.trim();
    command.toLowerCase();

    checkCommunicationTimeout();

    // Radio heartbeat
    if (command == "hb")
    {
        lastCommandTime = millis();
        return;
    }

    if (command.length() != 1)
    {
        return;
    }

    char key = command.charAt(0);

    // Validate command
    if (key != 'w' &&
        key != 's' &&
        key != 'a' &&
        key != 'd' &&
        key != 'r' &&
        key != 'x')
    {
        return;
    }

    lastReceivedKey = key;

    // Immediate stop and control activation
    if (key == 'x')
    {
        stopAllMotors();

        failsafeActive = false;

        lastCommandTime = millis();
        lastMovementTime = millis();

        return;
    }

    // Require X before movement
    if (failsafeActive)
    {
        return;
    }

    requestedKey = key;

    lastCommandTime = millis();
    lastMovementTime = millis();
}



void sendStatus()
{
    char message[100];

    // Keep original status packet format.
    // Bow motor values remain neutral for compatibility.

    int messageLength = snprintf(
        message,
        sizeof(message),
        "STATUS,%c,%c,%d,%d,%d,%d,%d",
        lastReceivedKey,
        appliedKey,
        failsafeActive ? 1 : 0,
        pwmRearLeft,
        pwmRearRight,
        1500,
        1500
    );

    if (messageLength <= 0 ||
        messageLength >= (int)sizeof(message))
    {
        return;
    }

    uint8_t packet[105];

    packet[0] = 0x02;
    packet[1] = 0x06;

    packet[2] = messageLength & 0xFF;
    packet[3] = (messageLength >> 8) & 0xFF;

    memcpy(
        &packet[4],
        message,
        messageLength
    );

    uint8_t checksum = 0;

    for (int i = 0;
         i < 4 + messageLength;
         i++)
    {
        checksum ^= packet[i];
    }

    packet[4 + messageLength] = checksum;

    size_t packetLength = 5 + messageLength;

    if (setebos.availableForWrite() >=
        packetLength)
    {
        setebos.write(
            packet,
            packetLength
        );
    }
}



void processPacket(
    const uint8_t* packet,
    size_t length)
{
    if (length < 11 ||
        packet[1] != 0x84)
    {
        return;
    }

    size_t payloadLength =
        packet[2] |
        (packet[3] << 8);

    if (payloadLength <= 5 ||
        length != payloadLength + 5)
    {
        return;
    }

    uint8_t checksum = 0;

    for (size_t i = 0;
         i < length - 1;
         i++)
    {
        checksum ^= packet[i];
    }

    if (checksum != packet[length - 1])
    {
        return;
    }

    size_t messageLength =
        payloadLength - 5;

    char message[33];

    if (messageLength >= sizeof(message))
    {
        return;
    }

    memcpy(
        message,
        &packet[9],
        messageLength
    );

    message[messageLength] = '\0';

    handleCommand(String(message));
}



void receiveRadioData()
{
    if (bufferIndex > 0 &&
        millis() - lastByteTime >=
        PACKET_TIMEOUT)
    {
        bufferIndex = 0;
    }

    // Limit processing per loop
    for (int count = 0;
         count < 256 && setebos.available();
         count++)
    {
        uint8_t b = setebos.read();

        if (bufferIndex == 0 &&
            b != 0x02)
        {
            continue;
        }

        lastByteTime = millis();

        buffer[bufferIndex++] = b;

        if (bufferIndex >= 4)
        {
            size_t payloadLength =
                buffer[2] |
                (buffer[3] << 8);

            size_t totalLength =
                payloadLength + 5;

            if (totalLength > sizeof(buffer))
            {
                bufferIndex = 0;
                continue;
            }

            if (bufferIndex == totalLength)
            {
                processPacket(
                    buffer,
                    totalLength
                );

                bufferIndex = 0;
            }
        }
    }
}



void printMotorStatus()
{
    Serial.println("-------------------------");

    Serial.print("Command: ");
    Serial.println(requestedKey);

    Serial.print("Left force [N]: ");
    Serial.println(currentLeftForce, 2);

    Serial.print("Right force [N]: ");
    Serial.println(currentRightForce, 2);

    Serial.print("Left PWM [us]: ");
    Serial.println(pwmRearLeft);

    Serial.print("Right PWM [us]: ");
    Serial.println(pwmRearRight);

    float totalForce =
        currentLeftForce +
        currentRightForce;

    float idealAcceleration =
        totalForce / BOAT_MASS;

    Serial.print("Estimated surge force [N]: ");
    Serial.println(totalForce, 2);

    Serial.print("Ideal acceleration [m/s2]: ");
    Serial.println(idealAcceleration, 3);

    Serial.print("Failsafe: ");
    Serial.println(
        failsafeActive ? "ACTIVE" : "OFF"
    );
}



void setup()
{
    Serial.begin(115200);

    if (!initPWM())
    {
        Serial.println(
            "ERROR: PWM initialization failed"
        );

        while (true)
        {
            delay(1000);
        }
    }

    stopAllMotors();

    // ESC arming
    delay(7000);

    // Original radio configuration
    setebos.begin(
        115200,
        SERIAL_8N1,
        18,
        17
    );

    delay(2000);

    lastMotorUpdate = millis();

    Serial.println(
        "HMS NEMO - BOAT READY"
    );

    Serial.println(
        "Two-motor force-based control"
    );

    Serial.println(
        "Waiting for X to enable control"
    );
}


// ==========================================
// MAIN LOOP
// ==========================================

void loop()
{
    checkCommunicationTimeout();

    receiveRadioData();

    checkCommunicationTimeout();

    updateMotors();

    // Status feedback to Land ESP32
    if (millis() - lastStatusTime >=
        STATUS_INTERVAL)
    {
        lastStatusTime = millis();

        sendStatus();
    }

    // Local serial monitor
    static unsigned long lastPrint = 0;

    if (millis() - lastPrint >= 1000)
    {
        lastPrint = millis();

        printMotorStatus();
    }
}
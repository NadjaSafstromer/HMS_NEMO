
#include <Arduino.h>

HardwareSerial setebos(1);


// Motor pins
const int REAR_LEFT_PIN  = 4;
const int REAR_RIGHT_PIN = 5;
const int BOW_LEFT_PIN   = 11;
const int BOW_RIGHT_PIN  = 13;


// LEDC channels
const int REAR_LEFT_CHANNEL  = 0;
const int REAR_RIGHT_CHANNEL = 1;
const int BOW_LEFT_CHANNEL   = 2;
const int BOW_RIGHT_CHANNEL  = 3;


// PWM configuration
const int PWM_FREQUENCY  = 50;
const int PWM_RESOLUTION = 14;

const int PWM_MIN     = 1100;
const int PWM_MAX     = 1900;
const int PWM_NEUTRAL = 1500;


// Test duration
const unsigned long INDIVIDUAL_TEST_MS = 30000;
const unsigned long COMBINED_TEST_MS   = 10000;


// Communication safety
const unsigned long COMMAND_TIMEOUT = 500;

unsigned long lastCommandTime = 0;

bool failsafeActive = true;


// Radio receive buffer
uint8_t buffer[256];

size_t bufferIndex = 0;

unsigned long lastRadioByteTime = 0;

const unsigned long PACKET_TIMEOUT = 100;


// Test state
bool pwmReady = false;
bool testActive = false;

unsigned long testStartTime = 0;
unsigned long testDuration = 0;
unsigned long lastPrintTime = 0;

String activeMotor = "";

int activePWM = PWM_NEUTRAL;


// Convert microseconds to LEDC duty cycle
uint32_t microsecondsToDuty(int microseconds)
{
    const uint32_t maxDuty =
        (1UL << PWM_RESOLUTION);

    return (uint32_t)microseconds *
           maxDuty *
           PWM_FREQUENCY /
           1000000UL;
}


// Send PWM signals to all motors
void setMotors(int RL, int RR, int BL, int BR)
{
    RL = constrain(RL, PWM_MIN, PWM_MAX);
    RR = constrain(RR, PWM_MIN, PWM_MAX);
    BL = constrain(BL, PWM_MIN, PWM_MAX);
    BR = constrain(BR, PWM_MIN, PWM_MAX);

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
        microsecondsToDuty(BR));
}


// Stop all motors
void stopMotors()
{
    setMotors(
        PWM_NEUTRAL,
        PWM_NEUTRAL,
        PWM_NEUTRAL,
        PWM_NEUTRAL
    );

    testActive = false;
    activePWM = PWM_NEUTRAL;
}


// Communication failsafe
void checkCommunicationTimeout()
{
    if (!failsafeActive &&
        millis() - lastCommandTime >= COMMAND_TIMEOUT)
    {
        failsafeActive = true;

        stopMotors();

        Serial.println(
            "FAILSAFE: Communication lost!"
        );

        Serial.println(
            "Send X to enable control again"
        );
    }
}


// Handle incoming test commands
void handleCommand(String input)
{
    input.trim();
    input.toUpperCase();

    checkCommunicationTimeout();

    // Heartbeat
    if (input == "HB")
    {
        lastCommandTime = millis();

        return;
    }

    // Immediate stop and enable control
    if (input == "X")
    {
        stopMotors();

        failsafeActive = false;

        lastCommandTime = millis();

        Serial.println("TEST STOPPED");
        Serial.println("Control enabled");

        return;
    }

    // Require STOP before movement
    if (failsafeActive)
    {
        Serial.println(
            "Movement blocked - send X first"
        );

        return;
    }

    // Separate motor selection and PWM value
    int separator = input.indexOf(' ');

    if (separator == -1)
    {
        Serial.println(
            "Invalid command. Example: 1 1700"
        );

        return;
    }

    String motor = input.substring(0, separator);

    String pwmText = input.substring(separator + 1);

    pwmText.trim();

    // Validate numerical input
    if (pwmText.length() != 4)
    {
        Serial.println("Invalid PWM value");

        return;
    }

    for (unsigned int i = 0; i < pwmText.length(); i++)
    {
        if (!isDigit(pwmText.charAt(i)))
        {
            Serial.println("Invalid PWM value");

            return;
        }
    }

    int pwm = pwmText.toInt();

    // Validate PWM range
    if (pwm < PWM_MIN || pwm > PWM_MAX)
    {
        Serial.println(
            "ERROR: PWM outside allowed range"
        );

        return;
    }

    // Require neutral before starting another test
    if (testActive && pwm != PWM_NEUTRAL)
    {
        Serial.println(
            "Test already active - send X first"
        );

        return;
    }

    // Initially set all motors to neutral
    int RL = PWM_NEUTRAL;
    int RR = PWM_NEUTRAL;
    int BL = PWM_NEUTRAL;
    int BR = PWM_NEUTRAL;

    testDuration = INDIVIDUAL_TEST_MS;

    // Select motor
    if (motor == "1")
    {
        RL = pwm;
        activeMotor = "Rear Left";
    }
    else if (motor == "2")
    {
        RR = pwm;
        activeMotor = "Rear Right";
    }
    else if (motor == "3")
    {
        BL = pwm;
        activeMotor = "Bow Left";
    }
    else if (motor == "4")
    {
        BR = pwm;
        activeMotor = "Bow Right";
    }
    else if (motor == "ALL")
    {
        RL = pwm;
        RR = pwm;
        BL = pwm;
        BR = pwm;

        activeMotor = "All Motors";

        testDuration = COMBINED_TEST_MS;
    }
    else
    {
        Serial.println(
            "ERROR: Invalid motor selection"
        );

        return;
    }

    lastCommandTime = millis();

    // Neutral command
    if (pwm == PWM_NEUTRAL)
    {
        stopMotors();

        Serial.println("All motors neutral");

        return;
    }

    // Start test
    activePWM = pwm;

    setMotors(RL, RR, BL, BR);

    testStartTime = millis();
    lastPrintTime = testStartTime;

    testActive = true;

    Serial.println();
    Serial.println("TEST STARTED");

    Serial.print("Motor: ");
    Serial.println(activeMotor);

    Serial.print("PWM: ");
    Serial.print(activePWM);
    Serial.println(" us");

    Serial.print("Duration: ");
    Serial.print(testDuration / 1000);
    Serial.println(" seconds");
}


// Monitor active test
void updateTest()
{
    if (!testActive || failsafeActive)
    {
        return;
    }

    unsigned long currentTime = millis();

    unsigned long elapsedTime =
        currentTime - testStartTime;

    // Automatically stop when test is finished
    if (elapsedTime >= testDuration)
    {
        stopMotors();

        Serial.println();
        Serial.println("TEST COMPLETED");

        Serial.println(
            "All motors returned to 1500 us"
        );

        return;
    }

    // Print test status every second
    if (currentTime - lastPrintTime >= 1000)
    {
        lastPrintTime = currentTime;

        Serial.print("Motor: ");
        Serial.print(activeMotor);

        Serial.print(" | PWM: ");
        Serial.print(activePWM);

        Serial.print(" us | Time: ");
        Serial.print(elapsedTime / 1000);

        Serial.println(" s");
    }
}


// Process received radio packets
void processPacket(
    const uint8_t* packet,
    size_t length)
{
    if (length < 11 ||
        packet[0] != 0x02 ||
        packet[1] != 0x84)
    {
        return;
    }

    size_t payloadLength =
        packet[2] | (packet[3] << 8);

    if (payloadLength < 6 ||
        length != payloadLength + 5)
    {
        return;
    }

    // Verify checksum
    uint8_t checksum = 0;

    for (size_t i = 0; i < length - 1; i++)
    {
        checksum ^= packet[i];
    }

    if (checksum != packet[length - 1])
    {
        return;
    }

    // Remove five radio metadata bytes
    size_t messageLength = payloadLength - 5;

    if (messageLength > 32)
    {
        return;
    }

    String command = "";

    // Application data starts at byte 9
    for (size_t i = 0; i < messageLength; i++)
    {
        command += (char)packet[9 + i];
    }

    if (command != "HB")
    {
        Serial.print("Received: ");
        Serial.println(command);
    }

    handleCommand(command);
}


// Receive radio data
void receiveRadio()
{
    if (bufferIndex > 0 &&
        millis() - lastRadioByteTime >= PACKET_TIMEOUT)
    {
        bufferIndex = 0;
    }

    while (setebos.available())
    {
        checkCommunicationTimeout();
        updateTest();

        uint8_t b = setebos.read();

        lastRadioByteTime = millis();

        if (bufferIndex == 0 && b != 0x02)
        {
            continue;
        }

        if (bufferIndex >= sizeof(buffer))
        {
            bufferIndex = 0;

            continue;
        }

        buffer[bufferIndex++] = b;

        if (bufferIndex >= 4)
        {
            size_t payloadLength =
                buffer[2] | (buffer[3] << 8);

            size_t totalLength =
                4 + payloadLength + 1;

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


// Setup
void setup()
{
    Serial.begin(115200);

    bool ok1 = ledcAttachChannel(
        REAR_LEFT_PIN,
        PWM_FREQUENCY,
        PWM_RESOLUTION,
        REAR_LEFT_CHANNEL
    );

    bool ok2 = ledcAttachChannel(
        REAR_RIGHT_PIN,
        PWM_FREQUENCY,
        PWM_RESOLUTION,
        REAR_RIGHT_CHANNEL
    );

    bool ok3 = ledcAttachChannel(
        BOW_LEFT_PIN,
        PWM_FREQUENCY,
        PWM_RESOLUTION,
        BOW_LEFT_CHANNEL
    );

    bool ok4 = ledcAttachChannel(
        BOW_RIGHT_PIN,
        PWM_FREQUENCY,
        PWM_RESOLUTION,
        BOW_RIGHT_CHANNEL
    );

    if (!(ok1 && ok2 && ok3 && ok4))
    {
        Serial.println(
            "ERROR: LEDC initialization failed!"
        );

        return;
    }

    pwmReady = true;

    // ESC arming
    stopMotors();

    Serial.println("Arming ESCs...");

    delay(7000);

    // Initialize radio
    setebos.begin(
        115200,
        SERIAL_8N1,
        18,
        17
    );

    delay(2000);

    Serial.println("HMS NEMO - BOAT READY");
    Serial.println("Send X to enable control");
}


// Main loop
void loop()
{
    if (!pwmReady)
    {
        return;
    }

    checkCommunicationTimeout();

    receiveRadio();

    checkCommunicationTimeout();

    updateTest();
}
#include "motor_pwm.h"

// GPIO pins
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
const int PWM_FREQUENCY = 50;
const int PWM_RESOLUTION = 14;

const int PWM_MIN = 1200;
const int PWM_MAX = 1800;
const int PWM_NEUTRAL = 1500;

static bool pwmReady = false;

// PWM conversion
uint32_t microsecondsToDuty(int microseconds)
{
    const uint32_t maxDuty = (1UL << PWM_RESOLUTION);

    return (uint64_t)microseconds * maxDuty
           * PWM_FREQUENCY / 1000000ULL;
}

// Motor functions
void setMotors(int RL, int RR, int BL, int B_R)
{
    if (!pwmReady)
    {
        return;
    }

    RL = constrain(RL, PWM_MIN, PWM_MAX);
    RR = constrain(RR, PWM_MIN, PWM_MAX);
    BL = constrain(BL, 1400, 1600);
    B_R = constrain(B_R, 1400, 1600);

    ledcWriteChannel(
        REAR_LEFT_CHANNEL,
        microsecondsToDuty(RL)
    );

    ledcWriteChannel(
        REAR_RIGHT_CHANNEL,
        microsecondsToDuty(RR)
    );

    ledcWriteChannel(
        BOW_LEFT_CHANNEL,
        microsecondsToDuty(BL)
    );

    ledcWriteChannel(
        BOW_RIGHT_CHANNEL,
        microsecondsToDuty(B_R)
    );
}

void stopMotors()
{
    setMotors(
        PWM_NEUTRAL,
        PWM_NEUTRAL,
        PWM_NEUTRAL,
        PWM_NEUTRAL
    );
}

// PWM initialization
bool initPWM()
{
    pwmReady = false;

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
        if (ok1) ledcDetach(REAR_LEFT_PIN);
        if (ok2) ledcDetach(REAR_RIGHT_PIN);
        if (ok3) ledcDetach(BOW_LEFT_PIN);
        if (ok4) ledcDetach(BOW_RIGHT_PIN);

        Serial.println("ERROR: LEDC initialization failed!");
        return false;
    }

    pwmReady = true;

    stopMotors();

    Serial.println("PWM initialized successfully");

    return true;
}
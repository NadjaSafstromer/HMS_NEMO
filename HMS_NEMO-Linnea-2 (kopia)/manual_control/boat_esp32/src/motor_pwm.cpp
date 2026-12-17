#include "motor_pwm.h"

// GPIO pins
const int REAR_LEFT_PIN  = 4;
const int REAR_RIGHT_PIN = 5;

// LEDC channels
const int REAR_LEFT_CHANNEL  = 0;
const int REAR_RIGHT_CHANNEL = 1;

// PWM configuration
const int PWM_FREQUENCY = 50;
const int PWM_RESOLUTION = 14;

// PWM limits
const int PWM_MIN = 1200;
const int PWM_MAX = 1800;
const int PWM_NEUTRAL = 1500;

static bool pwmReady = false;


// Convert microseconds to LEDC duty cycle
uint32_t microsecondsToDuty(int microseconds)
{
    microseconds = constrain(
        microseconds,
        PWM_MIN,
        PWM_MAX
    );

    return (
        (uint32_t)microseconds *
        ((1UL << PWM_RESOLUTION) - 1)
    ) / 20000;
}


// Set individual motor PWM
void setMotors(int RL, int RR)
{
    if (!pwmReady)
    {
        return;
    }

    RL = constrain(RL, PWM_MIN, PWM_MAX);
    RR = constrain(RR, PWM_MIN, PWM_MAX);

    ledcWrite(
        REAR_LEFT_CHANNEL,
        microsecondsToDuty(RL)
    );

    ledcWrite(
        REAR_RIGHT_CHANNEL,
        microsecondsToDuty(RR)
    );
}


// Stop both motors
void stopMotors()
{
    setMotors(
        PWM_NEUTRAL,
        PWM_NEUTRAL
    );
}


// Initialize PWM outputs
bool initPWM()
{
    pwmReady = false;

    double frequencyLeft = ledcSetup(
        REAR_LEFT_CHANNEL,
        PWM_FREQUENCY,
        PWM_RESOLUTION
    );

    double frequencyRight = ledcSetup(
        REAR_RIGHT_CHANNEL,
        PWM_FREQUENCY,
        PWM_RESOLUTION
    );

    if (frequencyLeft == 0 ||
        frequencyRight == 0)
    {
        Serial.println(
            "ERROR: LEDC initialization failed!"
        );

        return false;
    }

    // Set neutral before attaching GPIO pins
    ledcWrite(
        REAR_LEFT_CHANNEL,
        microsecondsToDuty(PWM_NEUTRAL)
    );

    ledcWrite(
        REAR_RIGHT_CHANNEL,
        microsecondsToDuty(PWM_NEUTRAL)
    );

    ledcAttachPin(
        REAR_LEFT_PIN,
        REAR_LEFT_CHANNEL
    );

    ledcAttachPin(
        REAR_RIGHT_PIN,
        REAR_RIGHT_CHANNEL
    );

    pwmReady = true;

    stopMotors();

    Serial.println(
        "Two-motor PWM initialized successfully"
    );

    return true;
}
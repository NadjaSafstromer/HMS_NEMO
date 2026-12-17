#include <Arduino.h>
#include "motor_calibrate.h"

struct CalibrationPoint
{
    float force;
    int pwm;
};

// Rear left - Forward
// Rear left - Forward
static const CalibrationPoint RL_FORWARD[] =
{
    {0.00f, 1500},
    {3.76f, 1600},
    {14.17f, 1700},
    {24.23f, 1800}
};

// Rear right - Forward
static const CalibrationPoint RR_FORWARD[] =
{
    {0.00f, 1500},
    {5.56f, 1600},
    {17.30f, 1700},
    {31.31f, 1800}
};

// Rear left - Reverse
static const CalibrationPoint RL_REVERSE[] =
{
    {0.00f, 1500},
    {2.58f, 1400},
    {11.04f, 1300},
    {24.35f, 1200}
};

// Rear right - Reverse
static const CalibrationPoint RR_REVERSE[] =
{
    {0.00f, 1500},
    {3.13f, 1400},
    {11.59f, 1300},
    {24.81f, 1200}
};


// Linear interpolation
static int interpolatePWM(
    float force,
    const CalibrationPoint* table,
    size_t count
)
{
    if (force <= 0.0f)
    {
        return 1500;
    }

    if (force >= table[count - 1].force)
    {
        return table[count - 1].pwm;
    }

    for (size_t i = 0; i < count - 1; i++)
    {
        float f1 = table[i].force;
        float f2 = table[i + 1].force;

        int pwm1 = table[i].pwm;
        int pwm2 = table[i + 1].pwm;

        if (force >= f1 && force <= f2)
        {
            float ratio =
                (force - f1) / (f2 - f1);

            return roundf(
                pwm1 + ratio * (pwm2 - pwm1)
            );
        }
    }

    return 1500;
}


// Convert requested force to PWM
int MotorCalibration::forceToPWM(
    MotorID motor,
    float force
)
{
    if (force == 0.0f)
    {
        return 1500;
    }

    // Forward
    if (force > 0.0f)
    {
        if (motor == MotorID::REAR_LEFT)
        {
            return interpolatePWM(
                force,
                RL_FORWARD,
                4
            );
        }

        return interpolatePWM(
            force,
            RR_FORWARD,
            4
        );
    }

    // Reverse
    float reverseForce = -force;

    if (motor == MotorID::REAR_LEFT)
    {
        return interpolatePWM(
            reverseForce,
            RL_REVERSE,
            4
        );
    }

    return interpolatePWM(
        reverseForce,
        RR_REVERSE,
        4
    );
}
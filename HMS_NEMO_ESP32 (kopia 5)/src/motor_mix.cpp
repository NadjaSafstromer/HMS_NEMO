#include "motor_mix.h"
#include <Arduino.h>

const int PWM_NEUTRAL = 1500;
const int PWM_MIN = 1200;
const int PWM_MAX = 1800;

const int BOW_MIN = 1200;
const int BOW_MAX = 1800;

MotorOutput MotorMixer::calculate(
    const MovementCommand& command,
    int rearPower,
    int bowPower)
{
    // Initialize all motors to neutral
    MotorOutput motors = {
        PWM_NEUTRAL,
        PWM_NEUTRAL,
        PWM_NEUTRAL,
        PWM_NEUTRAL
    };

    // Rear Left - GPIO 4 (Q/A)
    if (command.rearLeft > 0)
    {
        motors.rearLeft = PWM_NEUTRAL + rearPower;
    }
    else if (command.rearLeft < 0)
    {
        motors.rearLeft = PWM_NEUTRAL - rearPower;
    }

    // Rear Right - GPIO 5 (W/S)
    if (command.rearRight > 0)
    {
        motors.rearRight = PWM_NEUTRAL + rearPower;
    }
    else if (command.rearRight < 0)
    {
        motors.rearRight = PWM_NEUTRAL - rearPower;
    }

    // Bow Left - GPIO 11 (E/D)
    if (command.bowLeft > 0)
    {
        motors.bowLeft = PWM_NEUTRAL + bowPower;
    }
    else if (command.bowLeft < 0)
    {
        motors.bowLeft = PWM_NEUTRAL - bowPower;
    }

    // Bow Right - GPIO 13 (R/F)
    if (command.bowRight > 0)
    {
        motors.bowRight = PWM_NEUTRAL + bowPower;
    }
    else if (command.bowRight < 0)
    {
        motors.bowRight = PWM_NEUTRAL - bowPower;
    }

    // Limit PWM signals
    motors.rearLeft = constrain(
        motors.rearLeft, PWM_MIN, PWM_MAX);

    motors.rearRight = constrain(
        motors.rearRight, PWM_MIN, PWM_MAX);

    motors.bowLeft = constrain(
        motors.bowLeft, BOW_MIN, BOW_MAX);

    motors.bowRight = constrain(
        motors.bowRight, BOW_MIN, BOW_MAX);

    return motors;
}
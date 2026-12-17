#include <Arduino.h>
#include "motor_mix.h"

MotorOutput MotorMixer::calculate(
    const MovementCommand& command,
    float forwardForce,
    float reverseForce,
    float rotationForce)
{
    MotorOutput motors = {
        0.0f,
        0.0f
    };

    float surgeForce = 0.0f;

    // Forward
    if (command.surge > 0.0f)
    {
        surgeForce =
            command.surge * forwardForce;
    }

    // Backward
    else if (command.surge < 0.0f)
    {
        surgeForce =
            command.surge * reverseForce;
    }

    // Rotation
    float yawForce =
        command.yaw * rotationForce;

    // Differential thrust
    motors.rearLeft =
        surgeForce - yawForce;

    motors.rearRight =
        surgeForce + yawForce;

    // Force limits in Newton
    motors.rearLeft = constrain(
        motors.rearLeft,
        -reverseForce,
        forwardForce
    );

    motors.rearRight = constrain(
        motors.rearRight,
        -reverseForce,
        forwardForce
    );

    return motors;
}
#ifndef MOTOR_MIX_H
#define MOTOR_MIX_H

#include "motor_command.h"

struct MotorOutput
{
    float rearLeft;
    float rearRight;
};

class MotorMixer
{
public:

    MotorOutput calculate(
        const MovementCommand& command,
        float forwardForce,
        float reverseForce,
        float rotationForce
    );
};

#endif
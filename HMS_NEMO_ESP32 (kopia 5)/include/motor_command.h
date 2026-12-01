#ifndef MOTOR_COMMAND_H
#define MOTOR_COMMAND_H

struct MovementCommand
{
    float rearLeft;
    float rearRight;
    float bowLeft;
    float bowRight;
};

class ManualController
{
public:
    MovementCommand processInput(char key);
};

#endif
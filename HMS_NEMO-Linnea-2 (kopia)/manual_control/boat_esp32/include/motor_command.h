#ifndef MOTOR_COMMAND_H
#define MOTOR_COMMAND_H

struct MovementCommand
{
    float surge; // Forward / Backward
    float yaw;   // Rotation
};

class ManualController
{
public:
    MovementCommand processInput(char key);
};

#endif
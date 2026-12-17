#include "motor_command.h"
#include <cctype>

MovementCommand ManualController::processInput(char key)
{
    MovementCommand command = {
        0.0f,
        0.0f
    };

    switch (std::tolower(
        static_cast<unsigned char>(key)))
    {
        case 'w':
            command.surge = 1.0f;
            break;

        case 's':
            command.surge = -1.0f;
            break;

        case 'a':
            command.yaw = 1.0f;
            break;

        case 'd':
            command.yaw = -1.0f;
            break;

        case 'r':
            // Gradual deceleration
            break;

        case 'x':
            // Immediate stop handled in main
            break;
    }

    return command;
}
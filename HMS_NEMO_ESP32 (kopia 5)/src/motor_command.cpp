#include "motor_command.h"
#include <cctype>

MovementCommand ManualController::processInput(char key)
{
    MovementCommand command = {0, 0, 0, 0};

    const float speed = 0.3f;

    switch (std::tolower(static_cast<unsigned char>(key)))
    {
        // Rear Left - GPIO 4
        case 'q':
            command.rearLeft = speed;
            break;

        case 'a':
            command.rearLeft = -speed;
            break;

        // Rear Right - GPIO 5
        case 'w':
            command.rearRight = speed;
            break;

        case 's':
            command.rearRight = -speed;
            break;

        // Bow Left - GPIO 11
        case 'e':
            command.bowLeft = speed;
            break;

        case 'd':
            command.bowLeft = -speed;
            break;

        // Bow Right - GPIO 13
        case 'r':
            command.bowRight = speed;
            break;

        case 'f':
            command.bowRight = -speed;
            break;

        // Stop all motors
        case 'x':
            break;
    }

    return command;
}
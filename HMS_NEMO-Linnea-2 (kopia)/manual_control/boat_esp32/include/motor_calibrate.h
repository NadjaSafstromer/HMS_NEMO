#ifndef MOTOR_CALIBRATE_H
#define MOTOR_CALIBRATE_H

enum class MotorID
{
    REAR_LEFT,
    REAR_RIGHT
};

class MotorCalibration
{
public:

    static int forceToPWM(
        MotorID motor,
        float force
    );
};

#endif
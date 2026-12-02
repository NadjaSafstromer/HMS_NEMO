#ifndef MOTOR_PWM_H
#define MOTOR_PWM_H

#include <Arduino.h>

bool initPWM();

uint32_t microsecondsToDuty(int microseconds);

void setMotors(int RL, int RR, int BL, int B_R);

void stopMotors();

#endif
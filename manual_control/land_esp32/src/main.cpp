
#include <Arduino.h>

HardwareSerial setebos(1);

void sendCommand(char command) {
    uint8_t packet[] = {
        0x02,
        0x06,
        0x01,
        0x00,
        (uint8_t)command,
        0x00
    };

    for (int i = 0; i < 5; i++) {
        packet[5] ^= packet[i];
    }

    setebos.write(packet, sizeof(packet));

    Serial.print("Sent command: ");
    Serial.println(command);
}

void setup() {
    Serial.begin(115200);
    setebos.begin(115200, SERIAL_8N1, 18, 17);

    delay(2000);
    Serial.println("HMS NEMO - LAND READY");
}

void loop() {
    if (Serial.available()) {
        char command = Serial.read();

        if (command == 'w' || command == 's' ||
            command == 'a' || command == 'd' ||
            command == 'x' || command == 'r') {
            sendCommand(command);
        }
    }

    while (setebos.available()) {
        setebos.read();
    }
}


/*
#include <Arduino.h>

HardwareSerial setebos(1);

void sendCommand(const String& command) {
    if (command.length() == 0 || command.length() > 100) {
        return;
    }

    // Thyone-I broadcast packet
    uint8_t packet[105];

    packet[0] = 0x02;
    packet[1] = 0x06;
    packet[2] = command.length();
    packet[3] = 0x00;

    uint8_t checksum = 0;

    for (int i = 0; i < 4; i++) {
        checksum ^= packet[i];
    }

    for (size_t i = 0; i < command.length(); i++) {
        packet[4 + i] = command[i];
        checksum ^= packet[4 + i];
    }

    packet[4 + command.length()] = checksum;

    setebos.write(packet, command.length() + 5);
}

void setup() {
    Serial.begin(115200);
    Serial.setTimeout(20);

    setebos.begin(115200, SERIAL_8N1, 18, 17);

    delay(2000);
    Serial.println("HMS NEMO - LAND READY");
}

void loop() {
    // Receive commands from Python over USB
    if (Serial.available()) {
        String command = Serial.readStringUntil('\n');
        command.trim();

        if (command.length() > 0) {
            sendCommand(command);

            Serial.print("Sent: ");
            Serial.println(command);
        }
    }

    // Read radio responses to prevent UART buffer overflow
    while (setebos.available()) {
        setebos.read();
    }
}
*/
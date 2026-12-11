
#include <Arduino.h>

HardwareSerial setebos(1);

// Radio receive buffer
uint8_t radioBuffer[256];
size_t radioIndex = 0;
unsigned long lastRadioByte = 0;

// USB receive buffer
String serialBuffer = "";

// Send a Thyone-I broadcast packet
void sendRadioPacket(const String& payload) {
    size_t payloadLength = payload.length();

    if (payloadLength == 0 || payloadLength > 100) {
        return;
    }

    uint8_t packet[105];

    packet[0] = 0x02;
    packet[1] = 0x06;
    packet[2] = payloadLength & 0xFF;
    packet[3] = (payloadLength >> 8) & 0xFF;

    for (size_t i = 0; i < payloadLength; i++) {
        packet[4 + i] = payload[i];
    }

    uint8_t checksum = 0;

    for (size_t i = 0; i < payloadLength + 4; i++) {
        checksum ^= packet[i];
    }

    packet[payloadLength + 4] = checksum;

    setebos.write(packet, payloadLength + 5);
}

// Process incoming commands from Python
void processSerialCommand(const String& command) {
    if (command.startsWith("TEST,")) {
        sendRadioPacket(command);

        Serial.print("TX,");
        Serial.println(command.substring(5));
    }
}

// Process incoming radio packets
void processRadioPacket(const uint8_t* packet, size_t length) {
    if (length < 5) {
        return;
    }

    // Verify checksum
    uint8_t checksum = 0;

    for (size_t i = 0; i < length - 1; i++) {
        checksum ^= packet[i];
    }

    if (checksum != packet[length - 1]) {
        Serial.println("ERROR,CHECKSUM");
        return;
    }

    // Only process received radio data indications
    if (packet[1] != 0x84) {
        return;
    }

    // Skip header and radio metadata
    if (length < 11) {
        return;
    }

    String payload = "";

    for (size_t i = 9; i < length - 1; i++) {
        payload += (char)packet[i];
    }

    // Forward acknowledgements to Python
    if (payload.startsWith("ACK,")) {
        Serial.println(payload);
    }
}

// Read incoming USB serial data
void readSerial() {
    while (Serial.available()) {
        char c = Serial.read();

        if (c == '\n') {
            serialBuffer.trim();

            if (serialBuffer.length() > 0) {
                processSerialCommand(serialBuffer);
            }

            serialBuffer = "";
        }
        else if (c != '\r') {
            if (serialBuffer.length() < 100) {
                serialBuffer += c;
            }
            else {
                serialBuffer = "";
            }
        }
    }
}

// Read incoming radio data
void readRadio() {
    // Reset incomplete packets after timeout
    if (radioIndex > 0 &&
        millis() - lastRadioByte > 100) {
        radioIndex = 0;
    }

    while (setebos.available()) {
        uint8_t byteReceived = setebos.read();

        lastRadioByte = millis();

        // Wait for packet start
        if (radioIndex == 0 && byteReceived != 0x02) {
            continue;
        }

        if (radioIndex >= sizeof(radioBuffer)) {
            radioIndex = 0;
            continue;
        }

        radioBuffer[radioIndex++] = byteReceived;

        if (radioIndex >= 4) {
            size_t payloadLength =
                radioBuffer[2] |
                (radioBuffer[3] << 8);

            size_t totalLength = 4 + payloadLength + 1;

            if (totalLength > sizeof(radioBuffer)) {
                radioIndex = 0;
                continue;
            }

            if (radioIndex == totalLength) {
                processRadioPacket(
                    radioBuffer,
                    totalLength
                );

                radioIndex = 0;
            }
        }
    }
}

void setup() {
    Serial.begin(115200);

    setebos.begin(
        115200,
        SERIAL_8N1,
        18,
        17
    );

    delay(2000);

    Serial.println("HMS NEMO - LAND TEST READY");
}

void loop() {
    readSerial();
    readRadio();
}

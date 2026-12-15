
#include <Arduino.h>

HardwareSerial setebos(1);

// Radio receive buffer
uint8_t buffer[256];
size_t bufferIndex = 0;

// Packet reception timeout
const unsigned long PACKET_TIMEOUT = 100;
unsigned long lastByteTime = 0;

// Boat feedback monitoring
const unsigned long FEEDBACK_TIMEOUT = 2000;
unsigned long lastFeedbackTime = 0;
bool feedbackAvailable = false;


// Send movement command to Boat ESP32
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


// Process received radio packets
void processPacket(const uint8_t* packet, size_t length) {

    // Check packet type and minimum length
    if (length < 11 || packet[1] != 0x84) {
        return;
    }

    size_t payloadLength =
        packet[2] | (packet[3] << 8);

    if (payloadLength <= 5 ||
        length != payloadLength + 5) {
        return;
    }

    // Verify checksum
    uint8_t checksum = 0;

    for (size_t i = 0; i < length - 1; i++) {
        checksum ^= packet[i];
    }

    if (checksum != packet[length - 1]) {
        Serial.println("WARNING: Invalid radio checksum");
        return;
    }

    // Extract application message
    size_t messageLength = payloadLength - 5;

    char message[100];

    if (messageLength >= sizeof(message)) {
        return;
    }

    memcpy(message, &packet[9], messageLength);
    message[messageLength] = '\0';

    // Only process Boat status messages
    if (strncmp(message, "STATUS,", 7) != 0) {
        return;
    }

    // Update feedback connection status
    lastFeedbackTime = millis();

    if (!feedbackAvailable) {
        feedbackAvailable = true;
        Serial.println("BOAT_FEEDBACK_CONNECTED");
    }

    // Forward status message to Python
    Serial.println(message);
}


// Receive radio data
void receiveRadioData() {

    // Discard incomplete packets after timeout
    if (bufferIndex > 0 &&
        millis() - lastByteTime >= PACKET_TIMEOUT) {

        bufferIndex = 0;
    }

    while (setebos.available()) {

        uint8_t b = setebos.read();

        if (bufferIndex == 0 && b != 0x02) {
            continue;
        }

        lastByteTime = millis();

        buffer[bufferIndex++] = b;

        if (bufferIndex >= 4) {

            size_t payloadLength =
                buffer[2] | (buffer[3] << 8);

            size_t totalLength =
                4 + payloadLength + 1;

            if (totalLength > sizeof(buffer)) {
                bufferIndex = 0;
                continue;
            }

            if (bufferIndex == totalLength) {

                processPacket(buffer, totalLength);
                bufferIndex = 0;
            }
        }
    }
}


// Monitor Boat feedback
void checkFeedbackTimeout() {

    if (feedbackAvailable &&
        millis() - lastFeedbackTime >= FEEDBACK_TIMEOUT) {

        feedbackAvailable = false;

        Serial.println("BOAT_FEEDBACK_LOST");
    }
}


void setup() {

    Serial.begin(115200);

    setebos.begin(115200, SERIAL_8N1, 18, 17);

    delay(2000);

    Serial.println("HMS NEMO - LAND READY");
    Serial.println("WAITING_FOR_BOAT_FEEDBACK");
}


void loop() {

    // Receive commands from computer
    if (Serial.available()) {

        char command = Serial.read();

        if (command == 'w' || command == 's' ||
            command == 'a' || command == 'd' ||
            command == 'x' || command == 'r') {

            sendCommand(command);
        }
    }

    // Receive status feedback from Boat
    receiveRadioData();

    // Monitor feedback connection
    checkFeedbackTimeout();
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
#include <Arduino.h>

HardwareSerial setebos(1);

// ==========================================
// RADIO CONFIGURATION
// ==========================================

// Radio receive buffer
uint8_t buffer[256];
size_t bufferIndex = 0;

// Packet reception timeout
const unsigned long PACKET_TIMEOUT = 100;
unsigned long lastByteTime = 0;

// ==========================================
// BOAT FEEDBACK MONITORING
// ==========================================

const unsigned long FEEDBACK_TIMEOUT = 2000;

unsigned long lastFeedbackTime = 0;
bool feedbackAvailable = false;

// ==========================================
// COMPUTER COMMUNICATION SAFETY
// ==========================================

const unsigned long COMPUTER_TIMEOUT = 500;

unsigned long lastComputerCommandTime = 0;

bool computerConnected = false;

// ==========================================
// HEARTBEAT
// ==========================================

const unsigned long HEARTBEAT_INTERVAL = 100;

unsigned long lastHeartbeat = 0;

// ==========================================
// SERIAL INPUT
// ==========================================

String serialInput = "";

bool inputOverflow = false;

String lastPrintedCommand = "";


// ==========================================
// SEND COMMAND TO BOAT ESP32
// ==========================================

void sendCommand(const String& command)
{
    size_t messageLength = command.length();

    if (messageLength == 0 ||
        messageLength > 32)
    {
        return;
    }

    uint8_t packet[37];

    // Original Thyone-I packet structure
    packet[0] = 0x02;
    packet[1] = 0x06;

    packet[2] = messageLength & 0xFF;
    packet[3] = (messageLength >> 8) & 0xFF;

    memcpy(
        &packet[4],
        command.c_str(),
        messageLength
    );

    // Calculate checksum
    uint8_t checksum = 0;

    for (size_t i = 0;
         i < 4 + messageLength;
         i++)
    {
        checksum ^= packet[i];
    }

    packet[4 + messageLength] = checksum;

    // Transmit radio packet
    setebos.write(
        packet,
        messageLength + 5
    );

    // Only print when the command changes
    if (command != "HB" &&
        command != lastPrintedCommand)
    {
        Serial.print("Sent command: ");
        Serial.println(command);

        lastPrintedCommand = command;
    }
}


// ==========================================
// PROCESS RECEIVED RADIO PACKETS
// ==========================================

void processPacket(
    const uint8_t* packet,
    size_t length)
{
    // Check packet type and minimum length
    if (length < 11 ||
        packet[1] != 0x84)
    {
        return;
    }

    size_t payloadLength =
        packet[2] |
        (packet[3] << 8);

    if (payloadLength <= 5 ||
        length != payloadLength + 5)
    {
        return;
    }

    // Verify checksum
    uint8_t checksum = 0;

    for (size_t i = 0;
         i < length - 1;
         i++)
    {
        checksum ^= packet[i];
    }

    if (checksum != packet[length - 1])
    {
        Serial.println(
            "WARNING: Invalid radio checksum"
        );

        return;
    }

    // Extract application message
    size_t messageLength =
        payloadLength - 5;

    char message[100];

    if (messageLength >= sizeof(message))
    {
        return;
    }

    memcpy(
        message,
        &packet[9],
        messageLength
    );

    message[messageLength] = '\0';

    // Only process Boat status messages
    if (strncmp(message, "STATUS,", 7) != 0)
    {
        return;
    }

    // Validate status fields
    char received;
    char applied;

    int failsafe;
    int rearLeft;
    int rearRight;
    int bowLeft;
    int bowRight;

    if (sscanf(
        message,
        "STATUS,%c,%c,%d,%d,%d,%d,%d",
        &received,
        &applied,
        &failsafe,
        &rearLeft,
        &rearRight,
        &bowLeft,
        &bowRight
    ) != 7)
    {
        return;
    }

    // Validate PWM values and failsafe
    if ((failsafe != 0 && failsafe != 1) ||
        rearLeft < 1200 ||
        rearLeft > 1800 ||
        rearRight < 1200 ||
        rearRight > 1800 ||
        bowLeft != 1500 ||
        bowRight != 1500)
    {
        return;
    }

    // Update feedback connection status
    lastFeedbackTime = millis();

    if (!feedbackAvailable)
    {
        feedbackAvailable = true;

        Serial.println(
            "BOAT_FEEDBACK_CONNECTED"
        );
    }

    // Forward original status message to Python
    // Do not change the message format
    Serial.println(message);
}


// ==========================================
// RECEIVE RADIO DATA
// ==========================================

void receiveRadioData()
{
    // Discard incomplete packets after timeout
    if (bufferIndex > 0 &&
        millis() - lastByteTime >= PACKET_TIMEOUT)
    {
        bufferIndex = 0;
    }

    // Limit processing per loop
    for (int count = 0;
         count < 256 && setebos.available();
         count++)
    {
        uint8_t b = setebos.read();

        if (bufferIndex == 0 &&
            b != 0x02)
        {
            continue;
        }

        lastByteTime = millis();

        buffer[bufferIndex++] = b;

        if (bufferIndex >= 4)
        {
            size_t payloadLength =
                buffer[2] |
                (buffer[3] << 8);

            size_t totalLength =
                4 + payloadLength + 1;

            if (totalLength > sizeof(buffer))
            {
                bufferIndex = 0;

                continue;
            }

            if (bufferIndex == totalLength)
            {
                processPacket(
                    buffer,
                    totalLength
                );

                bufferIndex = 0;
            }
        }
    }
}


// ==========================================
// MONITOR BOAT FEEDBACK
// ==========================================

void checkFeedbackTimeout()
{
    if (feedbackAvailable &&
        millis() - lastFeedbackTime >=
        FEEDBACK_TIMEOUT)
    {
        feedbackAvailable = false;
        computerConnected = false;

        Serial.println(
            "BOAT_FEEDBACK_LOST"
        );

        // Immediate stop request
        sendCommand("X");
    }
}


// ==========================================
// MONITOR COMPUTER CONNECTION
// ==========================================

void checkComputerTimeout()
{
    if (computerConnected &&
        millis() - lastComputerCommandTime >=
        COMPUTER_TIMEOUT)
    {
        computerConnected = false;

        // Stop if Python stops sending commands
        sendCommand("X");

        Serial.println(
            "COMPUTER_TIMEOUT - STOP"
        );
    }
}


// ==========================================
// HANDLE COMMANDS FROM PYTHON
// ==========================================

void handleComputerCommand(String command)
{
    command.trim();
    command.toUpperCase();

    // Validate command
    if (command != "W" &&
        command != "S" &&
        command != "A" &&
        command != "D" &&
        command != "R" &&
        command != "X")
    {
        return;
    }

    // Immediate stop is always permitted
    if (command == "X")
    {
        lastComputerCommandTime = millis();

        computerConnected = feedbackAvailable;

        sendCommand("X");

        return;
    }

    // Require active boat feedback
    if (!feedbackAvailable)
    {
        Serial.println(
            "ERROR: No boat feedback"
        );

        return;
    }

    // Require X after a computer timeout
    if (!computerConnected)
    {
        Serial.println(
            "Movement blocked - waiting for X"
        );

        return;
    }

    // Update computer connection
    lastComputerCommandTime = millis();

    // Forward command directly to Boat ESP32
    sendCommand(command);
}


// ==========================================
// RECEIVE SERIAL INPUT FROM PYTHON
// ==========================================

void readSerialInput()
{
    for (int count = 0;
         count < 128 && Serial.available();
         count++)
    {
        char received = Serial.read();

        if (received == '\n')
        {
            if (!inputOverflow)
            {
                handleComputerCommand(
                    serialInput
                );
            }

            serialInput = "";
            inputOverflow = false;
        }

        else if (received != '\r')
        {
            if (serialInput.length() < 32)
            {
                serialInput += received;
            }
            else
            {
                inputOverflow = true;
            }
        }
    }
}


// ==========================================
// SEND HEARTBEAT
// ==========================================

void updateHeartbeat()
{
    // Only send heartbeat when both
    // computer and boat communication are active

    if (feedbackAvailable &&
        computerConnected &&
        millis() - lastHeartbeat >=
        HEARTBEAT_INTERVAL)
    {
        lastHeartbeat = millis();

        sendCommand("HB");
    }
}


// ==========================================
// SETUP
// ==========================================

void setup()
{
    Serial.begin(115200);

    // Original radio configuration
    setebos.begin(
        115200,
        SERIAL_8N1,
        18,
        17
    );

    delay(2000);

    Serial.println("=========================");
    Serial.println("HMS NEMO - LAND READY");
    Serial.println("=========================");

    Serial.println("WAITING_FOR_BOAT_FEEDBACK");

    Serial.println("Python keyboard control");
    Serial.println("Two-motor differential control");

    Serial.println("W = Forward");
    Serial.println("S = Backward");
    Serial.println("A = Rotate Left");
    Serial.println("D = Rotate Right");
    Serial.println("R = Gradual Stop");
    Serial.println("X = Immediate Stop");

    Serial.println("PWM range: 1200-1800 us");
}


// ==========================================
// MAIN LOOP
// ==========================================

void loop()
{
    // Receive feedback from Boat ESP32
    receiveRadioData();

    // Monitor radio communication
    checkFeedbackTimeout();

    // Monitor Python communication
    checkComputerTimeout();

    // Receive commands from Python
    readSerialInput();

    // Send heartbeat
    updateHeartbeat();
}
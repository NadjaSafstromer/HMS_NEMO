
#include <Arduino.h>

HardwareSerial setebos(1);

const unsigned long HEARTBEAT_INTERVAL = 100;

unsigned long lastHeartbeat = 0;

String serialInput = "";
bool discardInput = false;


// Send radio packet
void sendCommand(const String& command)
{
    if (command.length() == 0 || command.length() > 32)
    {
        return;
    }

    uint8_t packet[37];

    packet[0] = 0x02;
    packet[1] = 0x06;
    packet[2] = command.length();
    packet[3] = 0x00;

    uint8_t checksum = 0;

    for (int i = 0; i < 4; i++)
    {
        checksum ^= packet[i];
    }

    for (size_t i = 0; i < command.length(); i++)
    {
        packet[4 + i] = command[i];
        checksum ^= packet[4 + i];
    }

    packet[4 + command.length()] = checksum;

    setebos.write(packet, command.length() + 5);
}


// Print available commands
void printInstructions()
{
    Serial.println();
    Serial.println("HMS NEMO - LAND READY");
    Serial.println("--------------------------");
    Serial.println("1 = Rear Left");
    Serial.println("2 = Rear Right");
    Serial.println("3 = Bow Left");
    Serial.println("4 = Bow Right");
    Serial.println("ALL = All motors");
    Serial.println();
    Serial.println("Example: 1 1700");
    Serial.println("Example: ALL 1600");
    Serial.println("X = Stop and enable control");
}


// Setup
void setup()
{
    Serial.begin(115200);

    setebos.begin(
        115200,
        SERIAL_8N1,
        18,
        17
    );

    delay(2000);

    printInstructions();
}


// Main loop
void loop()
{
    // Receive commands from computer
    while (Serial.available())
    {
        char received = Serial.read();

        if (received == '\n')
        {
            if (!discardInput)
            {
                serialInput.trim();
                serialInput.toUpperCase();

                if (serialInput.length() > 0)
                {
                    sendCommand(serialInput);

                    Serial.print("Sent: ");
                    Serial.println(serialInput);
                }
            }

            serialInput = "";
            discardInput = false;
        }
        else if (received != '\r' && !discardInput)
        {
            if (serialInput.length() < 32)
            {
                serialInput += received;
            }
            else
            {
                serialInput = "";
                discardInput = true;

                sendCommand("X");

                Serial.println("ERROR: Command too long");
            }
        }
    }

    // Send heartbeat
    if (millis() - lastHeartbeat >= HEARTBEAT_INTERVAL)
    {
        lastHeartbeat = millis();

        sendCommand("HB");
    }

    // Clear radio responses
    while (setebos.available())
    {
        setebos.read();
    }
}
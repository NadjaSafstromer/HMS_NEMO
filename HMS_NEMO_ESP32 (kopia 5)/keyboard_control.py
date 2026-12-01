import pygame
import serial
import time

# Serial configuration
SERIAL_PORT = "/dev/cu.usbserial-110"
BAUD_RATE = 9600

# Connect to ESP32
esp32 = serial.Serial(
    SERIAL_PORT,
    BAUD_RATE,
    timeout=1,
    write_timeout=0.5
)

# Wait for ESP32 and ESC initialization
time.sleep(9)

# Initialize Pygame
pygame.init()

screen = pygame.display.set_mode((600, 300))
pygame.display.set_caption("HMS NEMO Individual Motor Controller")

clock = pygame.time.Clock()

running = True
active_key = None

last_heartbeat = time.monotonic()

# Individual motor control
key_mapping = {
    pygame.K_q: "q",
    pygame.K_a: "a",

    pygame.K_w: "w",
    pygame.K_s: "s",

    pygame.K_e: "e",
    pygame.K_d: "d",

    pygame.K_r: "r",
    pygame.K_f: "f"
}


# Send command to ESP32
def send_command(command):
    esp32.write((command + "\n").encode("utf-8"))

    if command != "h":
        print("Sent:", command)


# Controller instructions
print("HMS NEMO Individual Motor Controller Ready!")

print("Q = Rear Left Forward")
print("A = Rear Left Reverse")

print("W = Rear Right Forward")
print("S = Rear Right Reverse")

print("E = Bow Left Forward")
print("D = Bow Left Reverse")

print("R = Bow Right Forward")
print("F = Bow Right Reverse")

print("X = Emergency Stop")


try:

    send_command("x")

    while running:

        for event in pygame.event.get():

            # Close controller
            if event.type == pygame.QUIT:

                send_command("x")
                active_key = None
                running = False
                break

            # Stop motors if window loses focus
            elif event.type == pygame.WINDOWFOCUSLOST:

                send_command("x")
                active_key = None

            # Key pressed
            elif event.type == pygame.KEYDOWN:

                # Emergency stop
                if event.key == pygame.K_x:

                    send_command("x")
                    active_key = None

                # Individual motor command
                elif (
                    event.key in key_mapping
                    and pygame.key.get_focused()
                ):

                    new_key = key_mapping[event.key]

                    if active_key != new_key:

                        active_key = new_key
                        send_command(active_key)

            # Key released
            elif event.type == pygame.KEYUP:

                if event.key in key_mapping:

                    released_key = key_mapping[event.key]

                    if active_key == released_key:

                        send_command("release")
                        active_key = None

        if not running:
            break

        # Additional focus safety check
        if not pygame.key.get_focused():

            if active_key is not None:

                send_command("x")
                active_key = None

        # Communication heartbeat
        current_time = time.monotonic()

        if current_time - last_heartbeat >= 0.25:

            if pygame.key.get_focused():
                send_command("h")
            else:
                send_command("x")

            last_heartbeat = current_time

        # Update controller window
        screen.fill((25, 30, 40))
        pygame.display.flip()

        clock.tick(60)


finally:

    # Stop all motors before closing
    try:
        send_command("x")

    except serial.SerialException:
        pass

    esp32.close()
    pygame.quit()
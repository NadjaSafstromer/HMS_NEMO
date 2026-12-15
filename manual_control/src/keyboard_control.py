

import pygame
import serial
import time

SERIAL_PORT = "COM4"
BAUD_RATE = 115200
SEND_INTERVAL = 0.1
DECEL_DURATION = 3.5

esp32 = serial.Serial(
    SERIAL_PORT,
    BAUD_RATE,
    timeout=1
)

time.sleep(3)

pygame.init()

screen = pygame.display.set_mode((600, 300))
pygame.display.set_caption("HMS NEMO Controller")

font = pygame.font.Font(None, 36)
clock = pygame.time.Clock()

running = True
last_send = 0

previous_command = "x"
decel_start = None
movement_blocked = True

MOVEMENT_KEYS = (
    pygame.K_w,
    pygame.K_UP,
    pygame.K_s,
    pygame.K_DOWN,
    pygame.K_a,
    pygame.K_LEFT,
    pygame.K_d,
    pygame.K_RIGHT
)


def send_command(command):
    esp32.write((command + "\n").encode("utf-8"))
    print("Sent:", command)


print("HMS NEMO Keyboard Controller Ready")
print("W / UP    = Forward")
print("S / DOWN  = Backward")
print("A / LEFT  = Rotate Left")
print("D / RIGHT = Rotate Right")
print("Release   = Gradual stop")
print("X         = Immediate stop")

try:

    while running:

        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                running = False

        keys = pygame.key.get_pressed()
        current_time = time.monotonic()

        command = "x"
        movement = "STOP"

        focused = pygame.key.get_focused()
        movement_pressed = any(keys[key] for key in MOVEMENT_KEYS)

        # Block movement when focus is lost or X is pressed
        if not focused or keys[pygame.K_x]:
            movement_blocked = True

        # Require all movement keys to be released before reactivation
        elif movement_blocked and not movement_pressed:
            movement_blocked = False


        if running and focused:

            if keys[pygame.K_x]:
                command = "x"
                movement = "IMMEDIATE STOP"

            elif movement_blocked:
                command = "x"
                movement = "RELEASE ALL MOVMENT KEYS"

            elif keys[pygame.K_w] or keys[pygame.K_UP]:
                command = "w"
                movement = "FORWARD"

            elif keys[pygame.K_s] or keys[pygame.K_DOWN]:
                command = "s"
                movement = "BACKWARD"

            elif keys[pygame.K_a] or keys[pygame.K_LEFT]:
                command = "a"
                movement = "ROTATE LEFT"

            elif keys[pygame.K_d] or keys[pygame.K_RIGHT]:
                command = "d"
                movement = "ROTATE RIGHT"

            else:

                # Start deceleration when a movement key is released
                if previous_command in ("w", "s", "a", "d"):
                    decel_start = current_time

                # Continue sending deceleration commands
                if decel_start is not None:

                    if current_time - decel_start < DECEL_DURATION:
                        command = "r"
                        movement = "DECELERATING"

        # Cancel deceleration when moving or stopping immediately
        if command != "r":
            decel_start = None

        # Send commands continuously or immediately on change
        if (
            current_time - last_send >= SEND_INTERVAL
            or command != previous_command
        ):
            send_command(command)
            last_send = current_time

        previous_command = command

        # Update controller window
        screen.fill((25, 30, 40))

        title = font.render(
            "HMS NEMO Controller",
            True,
            (255, 255, 255)
        )

        status = font.render(
            movement,
            True,
            (255, 255, 255)
        )

        screen.blit(title, (30, 30))
        screen.blit(status, (30, 130))

        pygame.display.flip()
        clock.tick(60)

except serial.SerialException as error:

    print("Serial connection lost:", error)

finally:

    try:
        send_command("x")

    except serial.SerialException:
        pass

    finally:
        esp32.close()
        pygame.quit()

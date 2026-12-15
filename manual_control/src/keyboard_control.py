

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
    timeout=0,
    write_timeout=0.1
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

# Boat feedback monitoring
FEEDBACK_TIMEOUT = 2.0

receive_buffer = bytearray()
last_feedback_time = None
feedback_connected = False
feedback_start_time = time.monotonic()
feedback_warning_printed = False

last_printed_command = None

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
    global last_printed_command

    esp32.write((command + "\n").encode("utf-8"))

    # Only print when the command changes
    if command != last_printed_command:
        print(f"[LAND] Sent command: {command}")
        last_printed_command = command

def process_feedback(message):
    global last_feedback_time
    global feedback_connected
    global feedback_warning_printed

    if not message.startswith("STATUS,"):
        return

    parts = message.split(",")

    if len(parts) != 8:
        return

    try:
        received = parts[1]
        applied = parts[2]
        failsafe = int(parts[3])

        rear_left = int(parts[4])
        rear_right = int(parts[5])
        bow_left = int(parts[6])
        bow_right = int(parts[7])

    except ValueError:
        return

    # Validate status fields
    if received not in ("-", "w", "s", "a", "d", "x", "r"):
        return

    if applied not in ("w", "s", "a", "d", "x"):
        return

    if failsafe not in (0, 1):
        return

    if not (
        1200 <= rear_left <= 1800
        and 1200 <= rear_right <= 1800
        and 1400 <= bow_left <= 1600
        and 1400 <= bow_right <= 1600
    ):
        return

    last_feedback_time = time.monotonic()

    if not feedback_connected:
        print("[BOAT] Feedback connected")

    feedback_connected = True
    feedback_warning_printed = False

    control_status = (
        "BLOCKED / FAILSAFE"
        if failsafe
        else "ENABLED"
    )

    print(
        f"[BOAT] Received: {received} | "
        f"Applied: {applied} | "
        f"Control: {control_status} | "
        f"RL: {rear_left} | "
        f"RR: {rear_right} | "
        f"BL: {bow_left} | "
        f"BR: {bow_right}"
    )

def read_feedback():
    global feedback_connected
    global feedback_warning_printed

    # Read available data without blocking
    available = min(esp32.in_waiting, 1024)

    if available > 0:
        receive_buffer.extend(esp32.read(available))

    # Process complete lines
    while b"\n" in receive_buffer:
        line, _, remaining = receive_buffer.partition(b"\n")

        receive_buffer[:] = remaining

        message = line.decode(
            "utf-8",
            errors="replace"
        ).strip()

        process_feedback(message)

    # Prevent unlimited buffer growth
    if len(receive_buffer) > 2048:
        receive_buffer.clear()

    # Monitor feedback timeout
    reference_time = (
        last_feedback_time
        if last_feedback_time is not None
        else feedback_start_time
    )

    if time.monotonic() - reference_time >= FEEDBACK_TIMEOUT:

        feedback_connected = False

        if not feedback_warning_printed:
            print("[WARNING] No feedback from Boat ESP32")
            feedback_warning_printed = True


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

        # Read status feedback from Boat ESP32
        read_feedback()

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

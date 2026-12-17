import pygame
import serial
import time

# ==========================================
# SERIAL CONFIGURATION
# ==========================================

SERIAL_PORT = "/dev/cu.usbserial-110"
BAUD_RATE = 115200

SEND_INTERVAL = 0.1
DECEL_DURATION = 3.5
FEEDBACK_TIMEOUT = 2.0

PWM_MIN = 1200
PWM_MAX = 1800
PWM_NEUTRAL = 1500

esp32 = serial.Serial(
    SERIAL_PORT,
    BAUD_RATE,
    timeout=0,
    write_timeout=0.1
)

time.sleep(3)

# ==========================================
# PYGAME CONFIGURATION
# ==========================================

pygame.init()

screen = pygame.display.set_mode((700, 420))
pygame.display.set_caption("HMS NEMO Controller")

font = pygame.font.Font(None, 36)
small_font = pygame.font.Font(None, 26)

clock = pygame.time.Clock()

running = True

# ==========================================
# CONTROL STATE
# ==========================================

last_send = 0

previous_command = "x"
decel_start = None

movement_blocked = True

last_printed_command = None

# ==========================================
# BOAT FEEDBACK
# ==========================================

receive_buffer = bytearray()

last_feedback_time = None
feedback_connected = False
feedback_start_time = time.monotonic()
feedback_warning_printed = False

boat_failsafe = True

rear_left = PWM_NEUTRAL
rear_right = PWM_NEUTRAL

received_command = "-"
applied_command = "x"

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


# ==========================================
# SEND COMMAND
# ==========================================

def send_command(command):

    global last_printed_command

    esp32.write(
        (command + "\n").encode("utf-8")
    )

    # Only print when the command changes
    if command != last_printed_command:

        print(f"[LAND] Sent command: {command}")

        last_printed_command = command


# ==========================================
# PROCESS BOAT FEEDBACK
# ==========================================

def process_feedback(message):

    global last_feedback_time
    global feedback_connected
    global feedback_warning_printed
    global boat_failsafe
    global rear_left
    global rear_right
    global received_command
    global applied_command

    if not message.startswith("STATUS,"):
        return

    parts = message.split(",")

    # Original radio status format retained
    if len(parts) != 8:
        return

    try:

        received = parts[1]
        applied = parts[2]

        failsafe = int(parts[3])

        pwm_left = int(parts[4])
        pwm_right = int(parts[5])

        # Unused bow motor fields
        bow_left = int(parts[6])
        bow_right = int(parts[7])

    except ValueError:
        return

    # Validate received command
    if received not in (
        "-", "w", "s", "a", "d", "r", "x"
    ):
        return

    # Validate applied command
    if applied not in (
        "w", "s", "a", "d", "r", "x"
    ):
        return

    if failsafe not in (0, 1):
        return

    # Validate rear motor PWM
    if not (
        PWM_MIN <= pwm_left <= PWM_MAX
        and PWM_MIN <= pwm_right <= PWM_MAX
    ):
        return

    # Bow motors are no longer used
    if bow_left != 1500 or bow_right != 1500:
        return

    last_feedback_time = time.monotonic()

    if not feedback_connected:

        print("[BOAT] Feedback connected")

    feedback_connected = True
    feedback_warning_printed = False

    boat_failsafe = bool(failsafe)

    rear_left = pwm_left
    rear_right = pwm_right

    received_command = received
    applied_command = applied

    control_status = (
        "BLOCKED / FAILSAFE"
        if boat_failsafe
        else "ENABLED"
    )

    print(
        f"[BOAT] Received: {received} | "
        f"Applied: {applied} | "
        f"Control: {control_status} | "
        f"RL: {rear_left} us | "
        f"RR: {rear_right} us"
    )


# ==========================================
# READ BOAT FEEDBACK
# ==========================================

def read_feedback():

    global feedback_connected
    global feedback_warning_printed

    available = min(
        esp32.in_waiting,
        1024
    )

    if available > 0:

        receive_buffer.extend(
            esp32.read(available)
        )

    # Process complete messages
    while b"\n" in receive_buffer:

        line, _, remaining = (
            receive_buffer.partition(b"\n")
        )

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

    if (
        time.monotonic() - reference_time
        >= FEEDBACK_TIMEOUT
    ):

        feedback_connected = False

        if not feedback_warning_printed:

            print(
                "[WARNING] No feedback from Boat ESP32"
            )

            feedback_warning_printed = True


# ==========================================
# CONTROLLER DISPLAY
# ==========================================

def draw_controller(movement):

    screen.fill((25, 30, 40))

    white = (255, 255, 255)
    green = (70, 220, 120)
    red = (240, 80, 80)
    yellow = (240, 200, 70)
    grey = (150, 150, 150)

    # Title
    title = font.render(
        "HMS NEMO Controller",
        True,
        white
    )

    screen.blit(title, (30, 25))

    # Boat connection
    if feedback_connected:

        connection_text = "Radio feedback: CONNECTED"
        connection_color = green

    else:

        connection_text = "Radio feedback: LOST / WAITING"
        connection_color = red

    connection = small_font.render(
        connection_text,
        True,
        connection_color
    )

    screen.blit(connection, (30, 80))

    # Failsafe status
    if not feedback_connected:

        safety_text = "Boat control: UNKNOWN"
        safety_color = red

    elif boat_failsafe:

        safety_text = "Boat control: FAILSAFE"
        safety_color = red

    else:

        safety_text = "Boat control: ENABLED"
        safety_color = green

    safety = small_font.render(
        safety_text,
        True,
        safety_color
    )

    screen.blit(safety, (30, 110))

    # Requested movement
    movement_text = font.render(
        movement,
        True,
        yellow
    )

    screen.blit(movement_text, (30, 165))

    # Motor PWM feedback
    if feedback_connected:

        left_value = f"{rear_left} us"
        right_value = f"{rear_right} us"
        applied_value = applied_command.upper()

    else:

        left_value = "--"
        right_value = "--"
        applied_value = "--"

    left_text = font.render(
        f"Rear Left:   {left_value}",
        True,
        white
    )

    right_text = font.render(
        f"Rear Right: {right_value}",
        True,
        white
    )

    screen.blit(left_text, (30, 225))
    screen.blit(right_text, (30, 265))

    applied_text = small_font.render(
        f"Boat applied command: {applied_value}",
        True,
        grey
    )

    screen.blit(applied_text, (30, 310))

    # Keyboard instructions
    instructions = small_font.render(
        "W/S: Forward/Reverse | A/D: Rotate | X: Stop",
        True,
        grey
    )

    screen.blit(instructions, (30, 355))

    limits = small_font.render(
        "PWM limits: 1200-1800 us",
        True,
        grey
    )

    screen.blit(limits, (30, 385))

    pygame.display.flip()


# ==========================================
# STARTUP INFORMATION
# ==========================================

print("HMS NEMO Keyboard Controller Ready")
print("Two-motor differential control")
print("PWM range: 1200-1800 us")
print("")
print("W / UP    = Forward")
print("S / DOWN  = Backward")
print("A / LEFT  = Rotate Left")
print("D / RIGHT = Rotate Right")
print("Release   = Gradual stop")
print("X         = Immediate stop")


# ==========================================
# MAIN LOOP
# ==========================================

try:

    while running:

        # Process Pygame events
        for event in pygame.event.get():

            if event.type == pygame.QUIT:

                running = False

        # Read feedback before allowing movement
        read_feedback()

        keys = pygame.key.get_pressed()

        current_time = time.monotonic()

        command = "x"
        movement = "STOP"

        focused = pygame.key.get_focused()

        movement_pressed = any(
            keys[key] for key in MOVEMENT_KEYS
        )

        # ==================================
        # SAFETY CONDITIONS
        # ==================================

        if not running:

            movement_blocked = True

        elif not focused:

            movement_blocked = True

        elif keys[pygame.K_x]:

            movement_blocked = True

        elif not feedback_connected:

            movement_blocked = True

        elif boat_failsafe:

            movement_blocked = True

        # Require all movement keys to be
        # released before reactivation
        elif movement_blocked and not movement_pressed:

            movement_blocked = False

        # ==================================
        # MOVEMENT COMMANDS
        # ==================================

        if not running:

            command = "x"
            movement = "STOP"

        elif not focused:

            command = "x"
            movement = "WINDOW NOT FOCUSED"

        elif keys[pygame.K_x]:

            command = "x"
            movement = "IMMEDIATE STOP"

        elif not feedback_connected:

            command = "x"
            movement = "WAITING FOR BOAT"

        elif boat_failsafe:

            command = "x"
            movement = "FAILSAFE - STOP"

        elif movement_blocked:

            command = "x"
            movement = "RELEASE ALL MOVEMENT KEYS"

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

            # Start gradual deceleration
            if previous_command in (
                "w", "s", "a", "d"
            ):

                decel_start = current_time

            # Continue requesting deceleration
            if decel_start is not None:

                if (
                    current_time - decel_start
                    < DECEL_DURATION
                ):

                    command = "r"
                    movement = "DECELERATING"

        # Cancel deceleration when moving
        # or requesting immediate stop
        if command != "r":

            decel_start = None

        # ==================================
        # TRANSMIT COMMAND
        # ==================================

        if (
            current_time - last_send >= SEND_INTERVAL
            or command != previous_command
        ):

            send_command(command)

            last_send = current_time

        previous_command = command

        # ==================================
        # UPDATE DISPLAY
        # ==================================

        draw_controller(movement)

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
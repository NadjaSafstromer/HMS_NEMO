
import serial
import time
import csv
import math
import statistics
import threading
from collections import Counter
from pathlib import Path
from datetime import datetime

# --------------------------------------------------
# Test configuration
# --------------------------------------------------

LAND_PORT = "COM4"
BOAT_PORT = "COM5"
BAUD_RATE = 115200

NUMBER_OF_PACKETS = 1000
SEND_INTERVAL = 0.1
ACK_TIMEOUT = 1.0

TEST_DISTANCE_M = 1.0

RESULTS_DIR = Path(__file__).resolve().parent / "results"
RESULTS_DIR.mkdir(exist_ok=True)

TEST_ID = datetime.now().strftime("%Y%m%d_%H%M%S")

# --------------------------------------------------
# Test data
# --------------------------------------------------

sent_packets = {}
land_tx = Counter()
boat_rx = {}
ack_rx = {}

boat_counts = Counter()
ack_counts = Counter()

raw_log = []
errors = []

stop_event = threading.Event()
data_lock = threading.Lock()

# --------------------------------------------------
# Serial reader
# --------------------------------------------------

def read_serial(connection, device):
    buffer = bytearray()

    try:
        while not stop_event.is_set():
            data = connection.read(
                connection.in_waiting or 1
            )

            if not data:
                continue

            buffer.extend(data)

            while b"\n" in buffer:
                raw_line, _, remaining = buffer.partition(b"\n")
                buffer = bytearray(remaining)

                timestamp = time.perf_counter()

                line = raw_line.decode(
                    "utf-8", errors="replace"
                ).strip()

                if not line:
                    continue

                parts = line.split(",")

                with data_lock:
                    raw_log.append(
                        (timestamp, device, line)
                    )

                    try:
                        if device == "LAND":
                            if parts[0] == "TX" and len(parts) == 2:
                                sequence = int(parts[1])
                                land_tx[sequence] += 1

                            elif parts[0] == "ACK" and len(parts) == 2:
                                sequence = int(parts[1])

                                ack_counts[sequence] += 1

                                if sequence not in ack_rx:
                                    ack_rx[sequence] = timestamp

                        elif device == "BOAT":
                            if parts[0] == "RX" and len(parts) == 4:
                                sequence = int(parts[1])
                                receive_time = int(parts[2])
                                count = int(parts[3])

                                boat_counts[sequence] += 1

                                if sequence not in boat_rx:
                                    boat_rx[sequence] = (
                                        receive_time,
                                        count
                                    )

                        if line.startswith("ERROR,"):
                            errors.append(
                                f"{device}: {line}"
                            )

                        if "TEST READY" in line:
                            errors.append(
                                f"{device}: Restart detected during test"
                            )

                    except ValueError:
                        errors.append(
                            f"{device}: Invalid data: {line}"
                        )

    except (serial.SerialException, OSError) as error:
        with data_lock:
            errors.append(
                f"{device}: Serial connection error: {error}"
            )

        stop_event.set()


# --------------------------------------------------
# Execute test
# --------------------------------------------------

print("HMS NEMO - Communication Test")
print("--------------------------------")
print(f"Land port: {LAND_PORT}")
print(f"Boat port: {BOAT_PORT}")
print(f"Packets: {NUMBER_OF_PACKETS}")
print(f"Interval: {SEND_INTERVAL * 1000:.0f} ms")
print(f"Distance: {TEST_DISTANCE_M} m")
print()

test_completed = False
threads = []

try:
    with serial.Serial(
        LAND_PORT,
        BAUD_RATE,
        timeout=0.01,
        write_timeout=1
    ) as land, serial.Serial(
        BOAT_PORT,
        BAUD_RATE,
        timeout=0.01
    ) as boat:

        print("Both ESP32 devices connected.")
        print("Waiting for initialization...")

        time.sleep(5)

        land.reset_input_buffer()
        boat.reset_input_buffer()

        threads = [
            threading.Thread(
                target=read_serial,
                args=(land, "LAND")
            ),
            threading.Thread(
                target=read_serial,
                args=(boat, "BOAT")
            )
        ]

        for thread in threads:
            thread.start()

        try:
            print("Starting communication test...\n")

            start_time = time.perf_counter()

            for sequence in range(1, NUMBER_OF_PACKETS + 1):

                if stop_event.is_set():
                    break

                scheduled_time = (
                    start_time
                    + (sequence - 1) * SEND_INTERVAL
                )

                remaining = (
                    scheduled_time - time.perf_counter()
                )

                if remaining > 0:
                    time.sleep(remaining)

                if stop_event.is_set():
                    break

                message = f"TEST,{sequence}\n"

                with data_lock:
                    send_time = time.perf_counter()

                    land.write(message.encode("utf-8"))

                    sent_packets[sequence] = send_time

                if sequence % 100 == 0:
                    print(
                        f"Sent {sequence}/{NUMBER_OF_PACKETS}"
                    )

            # Allow outstanding acknowledgements to arrive
            if not stop_event.is_set():
                stop_event.wait(ACK_TIMEOUT + 0.2)

            test_completed = (
                len(sent_packets) == NUMBER_OF_PACKETS
                and not stop_event.is_set()
            )

        finally:
            stop_event.set()

            for thread in threads:
                thread.join()

except KeyboardInterrupt:
    errors.append("Test interrupted by user.")

except (serial.SerialException, OSError) as error:
    errors.append(str(error))

# --------------------------------------------------
# Calculate results
# --------------------------------------------------

sent_ids = set(sent_packets)
tx_ids = sent_ids.intersection(land_tx)
received_ids = sent_ids.intersection(boat_rx)

valid_ack_ids = {
    sequence
    for sequence in sent_ids.intersection(ack_rx)
    if 0 <= ack_rx[sequence] - sent_packets[sequence]
    <= ACK_TIMEOUT
}

total_sent = len(sent_ids)
total_tx = len(tx_ids)
total_received = len(received_ids)
total_ack = len(valid_ack_ids)

forward_missing = sent_ids - received_ids
round_trip_missing = sent_ids - valid_ack_ids

ack_missing_after_rx = received_ids - valid_ack_ids

late_ack_ids = (
    sent_ids.intersection(ack_rx) - valid_ack_ids
)

boat_duplicates = sum(
    max(0, boat_counts[s] - 1)
    for s in sent_ids
)

ack_duplicates = sum(
    max(0, ack_counts[s] - 1)
    for s in sent_ids
)

forward_loss = (
    100 * len(forward_missing) / total_sent
    if total_sent else None
)

round_trip_loss = (
    100 * len(round_trip_missing) / total_sent
    if total_sent else None
)

rtt_values = [
    (ack_rx[s] - sent_packets[s]) * 1000
    for s in sorted(valid_ack_ids)
]

# Jitter: absolute RTT difference between
# consecutive sequence numbers
jitter_values = [
    abs(
        (ack_rx[s] - sent_packets[s]) * 1000
        - (ack_rx[s - 1] - sent_packets[s - 1]) * 1000
    )
    for s in sorted(valid_ack_ids)
    if s - 1 in valid_ack_ids
]

send_times = list(sent_packets.values())

actual_frequency = (
    (total_sent - 1)
    / (send_times[-1] - send_times[0])
    if total_sent > 1 else None
)

# --------------------------------------------------
# Data quality checks
# --------------------------------------------------

if total_tx != total_sent:
    errors.append("Missing Land TX confirmations.")

if set(ack_rx) - received_ids:
    errors.append("ACK received without matching Boat RX log.")

if any(count > 1 for count in land_tx.values()):
    errors.append("Duplicate Land TX confirmations.")

boat_counter_values = [
    int(line.split(",")[3])
    for _, device, line in raw_log
    if device == "BOAT"
    and line.startswith("RX,")
    and len(line.split(",")) == 4
    and line.split(",")[3].isdigit()
]

for previous, current in zip(
    boat_counter_values,
    boat_counter_values[1:]
):
    if current != previous + 1:
        errors.append("Gap or reset in Boat RX counter.")
        break

data_quality = (
    "OK"
    if test_completed and not errors
    else "REVIEW REQUIRED"
)

# --------------------------------------------------
# Save packet-level results
# --------------------------------------------------

packet_file = RESULTS_DIR / f"{TEST_ID}_packets.csv"

with packet_file.open(
    "w", newline="", encoding="utf-8"
) as file:

    writer = csv.writer(file)

    writer.writerow([
        "sequence",
        "send_time_s",
        "land_tx_confirmed",
        "boat_received",
        "boat_receive_time_us",
        "boat_receive_count",
        "ack_received",
        "ack_within_timeout",
        "rtt_ms",
        "boat_duplicates",
        "ack_duplicates"
    ])

    for sequence in sorted(sent_ids):

        boat_data = boat_rx.get(sequence, ("", ""))

        rtt = (
            (ack_rx[sequence] - sent_packets[sequence]) * 1000
            if sequence in ack_rx else ""
        )

        writer.writerow([
            sequence,
            sent_packets[sequence] - send_times[0],
            int(sequence in tx_ids),
            int(sequence in received_ids),
            boat_data[0],
            boat_data[1],
            int(sequence in ack_rx),
            int(sequence in valid_ack_ids),
            rtt,
            max(0, boat_counts[sequence] - 1),
            max(0, ack_counts[sequence] - 1)
        ])

# --------------------------------------------------
# Save raw serial log
# --------------------------------------------------

log_file = RESULTS_DIR / f"{TEST_ID}_raw_log.csv"

with log_file.open(
    "w", newline="", encoding="utf-8"
) as file:

    writer = csv.writer(file)
    writer.writerow(["timestamp_s", "device", "message"])
    writer.writerows(raw_log)

# --------------------------------------------------
# Generate summary
# --------------------------------------------------

summary = {
    "test_id": TEST_ID,
    "test_completed": test_completed,
    "data_quality": data_quality,
    "distance_m": TEST_DISTANCE_M,
    "target_frequency_hz": 1 / SEND_INTERVAL,
    "actual_frequency_hz": actual_frequency,
    "ack_timeout_ms": ACK_TIMEOUT * 1000,
    "packets_sent": total_sent,
    "land_tx_confirmed": total_tx,
    "boat_packets_received": total_received,
    "ack_received_within_timeout": total_ack,
    "forward_packets_missing": len(forward_missing),
    "round_trip_packets_missing": len(round_trip_missing),
    "ack_missing_after_boat_rx": len(ack_missing_after_rx),
    "late_or_invalid_ack": len(late_ack_ids),
    "forward_loss_percent": forward_loss,
    "round_trip_loss_percent": round_trip_loss,
    "boat_duplicates": boat_duplicates,
    "ack_duplicates": ack_duplicates
}

if rtt_values:
    sorted_rtt = sorted(rtt_values)

    p95_index = math.ceil(
        0.95 * len(sorted_rtt)
    ) - 1

    summary.update({
        "rtt_samples": len(rtt_values),
        "min_rtt_ms": min(rtt_values),
        "max_rtt_ms": max(rtt_values),
        "mean_rtt_ms": statistics.mean(rtt_values),
        "median_rtt_ms": statistics.median(rtt_values),
        "p95_rtt_ms": sorted_rtt[p95_index],
        "std_rtt_ms": statistics.pstdev(rtt_values),
        "mean_jitter_ms": (
            statistics.mean(jitter_values)
            if jitter_values else None
        )
    })

summary["error_count"] = len(errors)
summary["errors"] = " | ".join(errors)

summary_file = RESULTS_DIR / f"{TEST_ID}_summary.csv"

with summary_file.open(
    "w", newline="", encoding="utf-8"
) as file:

    writer = csv.writer(file)
    writer.writerow(["parameter", "value"])

    for parameter, value in summary.items():
        writer.writerow([parameter, value])

# --------------------------------------------------
# Print results
# --------------------------------------------------

print("\nCOMMUNICATION TEST RESULTS")
print("=" * 50)

for parameter, value in summary.items():
    if isinstance(value, float):
        print(f"{parameter}: {value:.3f}")
    else:
        print(f"{parameter}: {value}")

print("=" * 50)

print("\nResults saved:")
print(packet_file)
print(log_file)
print(summary_file)

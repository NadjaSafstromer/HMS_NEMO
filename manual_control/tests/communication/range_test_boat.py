
import serial
import time
import csv
import re
from pathlib import Path
from datetime import datetime
from collections import Counter

# --------------------------------------------------
# Test configuration
# --------------------------------------------------

BAUD_RATE = 115200
NUMBER_OF_PACKETS = 1000

RESULTS_DIR = Path(__file__).resolve().parent / "results" / "range"
RESULTS_DIR.mkdir(parents=True, exist_ok=True)

# --------------------------------------------------
# Test parameters
# --------------------------------------------------

print("\nHMS NEMO - BOAT RANGE TEST")
print("=" * 50)

port = input("Boat COM port [COM5]: ").strip() or "COM5"
test_id = input("Test ID: ").strip()

if not re.fullmatch(r"[A-Za-z0-9_-]+", test_id):
    raise SystemExit("Invalid test ID.")

distance = float(input("Distance [m]: "))
run = int(input("Run number: "))
environment = input("Environment [Indoor]: ").strip() or "Indoor"
obstacles = input("Obstacles / line of sight: ").strip()

packet_file = RESULTS_DIR / f"{test_id}_boat_packets.csv"
raw_file = RESULTS_DIR / f"{test_id}_boat_raw.csv"
metadata_file = RESULTS_DIR / f"{test_id}_boat_metadata.csv"

if any(p.exists() for p in (packet_file, raw_file, metadata_file)):
    raise SystemExit("Test ID already exists. Choose a new ID.")

# --------------------------------------------------
# Test data
# --------------------------------------------------

received_packets = []
raw_log = []
errors = []
sequence_counts = Counter()

previous_count = None
previous_time_us = None

rx_gaps = []

logger_ready = False
stopped_manually = False

buffer = bytearray()

# --------------------------------------------------
# Receive packets
# --------------------------------------------------

try:
    with serial.Serial(
        port,
        BAUD_RATE,
        timeout=0.01
    ) as connection:

        print("\nConnected to Boat ESP32.")

        time.sleep(5)
        connection.reset_input_buffer()

        print(f"Test ID: {test_id}")
        print(f"Distance: {distance} m")
        print(f"Expected packets: {NUMBER_OF_PACKETS}")

        start_time = time.perf_counter()
        logger_ready = True

        print("\nBOAT LOGGER READY")
        print("You can now start the Land test.")
        print("Press CTRL+C after the Land test has finished.\n")

        while True:

            data = connection.read(connection.in_waiting or 1)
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

                raw_log.append((timestamp, line))

                if line.startswith("RX,"):

                    try:
                        parts = line.split(",")

                        if len(parts) != 4:
                            raise ValueError("Invalid RX format")

                        seq = int(parts[1])
                        receive_time_us = int(parts[2])
                        receive_count = int(parts[3])

                        if not 0 <= receive_time_us < 2**32:
                            raise ValueError("Invalid timestamp")

                        sequence_counts[seq] += 1

                        if not 1 <= seq <= NUMBER_OF_PACKETS:
                            errors.append(
                                f"Unexpected sequence: {seq}"
                            )

                        # Check ESP32 packet counter

                        if previous_count is not None:

                            expected_count = (
                                previous_count + 1
                            ) % 2**32

                            if receive_count != expected_count:
                                errors.append(
                                    f"RX counter discontinuity: "
                                    f"{previous_count} -> {receive_count}"
                                )

                        # Calculate time between received packets

                        gap_ms = None

                        if previous_time_us is not None:

                            gap_ms = (
                                (receive_time_us - previous_time_us)
                                % 2**32
                            ) / 1000

                            rx_gaps.append(gap_ms)

                        previous_count = receive_count
                        previous_time_us = receive_time_us

                        received_packets.append([
                            len(received_packets) + 1,
                            seq,
                            round(timestamp - start_time, 7),
                            receive_time_us,
                            receive_count,
                            round(gap_ms, 3)
                            if gap_ms is not None else "",
                            int(sequence_counts[seq] > 1)
                        ])

                        total_received = len(received_packets)

                        if total_received % 100 == 0:
                            print(
                                f"Received {total_received} packets "
                                f"| Latest sequence: {seq}"
                            )

                    except ValueError as error:
                        errors.append(
                            f"Invalid message: {line} ({error})"
                        )

                elif line.startswith("ERROR"):
                    errors.append(line)
                    print(line)

                elif "TEST READY" in line:
                    errors.append("Unexpected ESP32 restart")
                    print("WARNING: ESP32 restarted during test")

except KeyboardInterrupt:
    stopped_manually = True
    print("\nBoat logger stopped.")

except (serial.SerialException, OSError) as error:
    errors.append(str(error))
    print(error)

# --------------------------------------------------
# Save received packets
# --------------------------------------------------

with packet_file.open("x", newline="", encoding="utf-8") as file:

    writer = csv.writer(file)

    writer.writerow([
        "arrival_index",
        "sequence",
        "pc_receive_time_s",
        "boat_receive_time_us",
        "boat_receive_count",
        "rx_gap_ms",
        "duplicate"
    ])

    writer.writerows(received_packets)

# --------------------------------------------------
# Save raw serial log
# --------------------------------------------------

with raw_file.open("x", newline="", encoding="utf-8") as file:

    writer = csv.writer(file)

    writer.writerow([
        "timestamp_s",
        "message"
    ])

    writer.writerows(raw_log)

# --------------------------------------------------
# Calculate preliminary results
# --------------------------------------------------

expected_sequences = set(range(1, NUMBER_OF_PACKETS + 1))

valid_sequences = set(sequence_counts) & expected_sequences

unique_received = len(valid_sequences)

total_received = len(received_packets)

duplicates = sum(
    max(0, count - 1)
    for count in sequence_counts.values()
)

missing_sequences = expected_sequences - valid_sequences

missing_count = len(missing_sequences)

data_quality = (
    "OK"
    if logger_ready and stopped_manually and not errors
    else "CHECK"
)

# --------------------------------------------------
# Save metadata
# --------------------------------------------------

metadata = {
    "test_id": test_id,
    "date": datetime.now().isoformat(),
    "distance_m": distance,
    "run": run,
    "environment": environment,
    "obstacles": obstacles,
    "port": port,
    "logger_ready": logger_ready,
    "stopped_manually": stopped_manually,
    "data_quality": data_quality,
    "expected_packets": NUMBER_OF_PACKETS,
    "total_received": total_received,
    "unique_received": unique_received,
    "duplicates": duplicates,
    "missing_expected_sequences": missing_count,
    "min_rx_gap_ms": min(rx_gaps) if rx_gaps else "",
    "mean_rx_gap_ms": (
        sum(rx_gaps) / len(rx_gaps) if rx_gaps else ""
    ),
    "max_rx_gap_ms": max(rx_gaps) if rx_gaps else "",
    "rx_gaps_ge_500_ms": sum(
        gap >= 500 for gap in rx_gaps
    ),
    "error_count": len(errors),
    "errors": "; ".join(errors)
}

with metadata_file.open("x", newline="", encoding="utf-8") as file:

    writer = csv.writer(file)

    writer.writerow(["parameter", "value"])
    writer.writerows(metadata.items())

# --------------------------------------------------
# Print results
# --------------------------------------------------

print("\n" + "=" * 50)
print("BOAT RANGE TEST RESULTS")
print("=" * 50)

print(f"Test ID: {test_id}")
print(f"Distance: {distance} m")
print(f"Expected packets: {NUMBER_OF_PACKETS}")
print(f"Total received: {total_received}")
print(f"Unique received: {unique_received}")
print(f"Duplicates: {duplicates}")
print(f"Missing expected sequences: {missing_count}")

if rx_gaps:

    print(f"Min RX gap: {min(rx_gaps):.3f} ms")

    print(
        f"Mean RX gap: "
        f"{sum(rx_gaps) / len(rx_gaps):.3f} ms"
    )

    print(f"Max RX gap: {max(rx_gaps):.3f} ms")

    print(
        f"RX gaps >= 500 ms: "
        f"{sum(gap >= 500 for gap in rx_gaps)}"
    )

if missing_sequences:

    print(
        "Missing sequences:",
        sorted(missing_sequences)
    )

print(f"Data quality: {data_quality}")

print("\nSaved files:")
print(packet_file)
print(raw_file)
print(metadata_file)

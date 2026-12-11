
import serial
import time
import csv
import threading
import re
from pathlib import Path
from datetime import datetime

# --------------------------------------------------
# Test configuration
# --------------------------------------------------

BAUD_RATE = 115200
NUMBER_OF_PACKETS = 1000
SEND_INTERVAL = 0.1
ACK_TIMEOUT = 1.0

RESULTS_DIR = Path(__file__).resolve().parent / "results" / "range"
RESULTS_DIR.mkdir(parents=True, exist_ok=True)

# --------------------------------------------------
# Test parameters
# --------------------------------------------------

print("\nHMS NEMO - LAND RANGE TEST")
print("=" * 50)

port = input("Land COM port [COM4]: ").strip() or "COM4"
test_id = input("Test ID: ").strip()

if not re.fullmatch(r"[A-Za-z0-9_-]+", test_id):
    raise SystemExit("Invalid test ID.")

distance = float(input("Distance [m]: "))
run = int(input("Run number: "))
environment = input("Environment [Indoor]: ").strip() or "Indoor"
obstacles = input("Obstacles / line of sight: ").strip()

packet_file = RESULTS_DIR / f"{test_id}_land_packets.csv"
raw_file = RESULTS_DIR / f"{test_id}_land_raw.csv"
metadata_file = RESULTS_DIR / f"{test_id}_land_metadata.csv"

if any(p.exists() for p in (packet_file, raw_file, metadata_file)):
    raise SystemExit("Test ID already exists. Choose a new ID.")

# --------------------------------------------------
# Test data
# --------------------------------------------------

sent_packets = {}
tx_counts = {}
ack_times = {}
ack_counts = {}
raw_log = []
errors = []

stop_event = threading.Event()
data_lock = threading.Lock()

test_completed = False

# --------------------------------------------------
# Serial reader
# --------------------------------------------------

def read_serial(connection):
    buffer = bytearray()

    try:
        while not stop_event.is_set():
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

                with data_lock:
                    raw_log.append((timestamp, line))

                    try:
                        if line.startswith("TX,"):
                            seq = int(line.split(",")[1])
                            tx_counts[seq] = tx_counts.get(seq, 0) + 1

                        elif line.startswith("ACK,"):
                            seq = int(line.split(",")[1])
                            ack_counts[seq] = ack_counts.get(seq, 0) + 1

                            if seq not in ack_times:
                                ack_times[seq] = timestamp

                        elif line.startswith("ERROR"):
                            errors.append(line)

                        elif "TEST READY" in line:
                            errors.append("Unexpected ESP32 restart")

                    except ValueError:
                        errors.append(f"Invalid message: {line}")

    except (serial.SerialException, OSError) as error:
        with data_lock:
            errors.append(str(error))
        stop_event.set()

# --------------------------------------------------
# Run test
# --------------------------------------------------

try:
    with serial.Serial(
        port,
        BAUD_RATE,
        timeout=0.01,
        write_timeout=1
    ) as connection:

        print("\nConnected to Land ESP32.")
        time.sleep(5)
        connection.reset_input_buffer()

        print(f"Test ID: {test_id}")
        print(f"Distance: {distance} m")
        print(f"Packets: {NUMBER_OF_PACKETS}")
        print(f"Frequency: {1 / SEND_INTERVAL} Hz")

        input("\nConfirm Boat logger is ready, then press ENTER...")

        reader = threading.Thread(
            target=read_serial,
            args=(connection,),
            daemon=True
        )
        reader.start()

        try:
            start_time = time.perf_counter()

            for seq in range(1, NUMBER_OF_PACKETS + 1):

                if stop_event.is_set():
                    break

                target_time = start_time + (seq - 1) * SEND_INTERVAL
                remaining = target_time - time.perf_counter()

                if remaining > 0:
                    time.sleep(remaining)

                if stop_event.is_set():
                    break

                message = f"TEST,{seq}\n".encode()

                with data_lock:
                    sent_packets[seq] = time.perf_counter()
                    written = connection.write(message)

                    if written != len(message):
                        errors.append(f"Incomplete write: {seq}")
                        break

                if seq % 100 == 0:
                    print(f"Sent {seq}/{NUMBER_OF_PACKETS}")

            time.sleep(ACK_TIMEOUT + 0.2)

            test_completed = (
                len(sent_packets) == NUMBER_OF_PACKETS
                and not stop_event.is_set()
                and not errors
            )

        finally:
            stop_event.set()
            reader.join()

except KeyboardInterrupt:
    print("\nTest interrupted.")
    errors.append("Test interrupted")

except (serial.SerialException, OSError) as error:
    errors.append(str(error))
    print(error)

# --------------------------------------------------
# Save packet results
# --------------------------------------------------

first_send = min(sent_packets.values(), default=0)

with packet_file.open("x", newline="", encoding="utf-8") as file:
    writer = csv.writer(file)

    writer.writerow([
        "sequence",
        "send_time_s",
        "land_tx_confirmed",
        "ack_received",
        "ack_within_timeout",
        "rtt_ms",
        "tx_duplicates",
        "ack_duplicates"
    ])

    for seq, send_time in sent_packets.items():

        ack_received = seq in ack_times

        rtt = (
            (ack_times[seq] - send_time) * 1000
            if ack_received else None
        )

        valid_ack = (
            rtt is not None
            and 0 <= rtt <= ACK_TIMEOUT * 1000
        )

        writer.writerow([
            seq,
            round(send_time - first_send, 7),
            int(seq in tx_counts),
            int(ack_received),
            int(valid_ack),
            round(rtt, 3) if rtt is not None else "",
            max(0, tx_counts.get(seq, 0) - 1),
            max(0, ack_counts.get(seq, 0) - 1)
        ])

# --------------------------------------------------
# Save raw serial log
# --------------------------------------------------

with raw_file.open("x", newline="", encoding="utf-8") as file:
    writer = csv.writer(file)
    writer.writerow(["timestamp_s", "message"])
    writer.writerows(raw_log)

# --------------------------------------------------
# Calculate preliminary results
# --------------------------------------------------

valid_rtts = []

for seq, send_time in sent_packets.items():
    if seq in ack_times:
        rtt = ack_times[seq] - send_time

        if 0 <= rtt <= ACK_TIMEOUT:
            valid_rtts.append(rtt * 1000)

total_sent = len(sent_packets)
total_ack = len(valid_rtts)

missing_tx = set(sent_packets) - set(tx_counts)
unexpected_sequences = (
    set(tx_counts) | set(ack_times)
) - set(sent_packets)

if missing_tx:
    errors.append(f"Missing TX confirmations: {len(missing_tx)}")

if unexpected_sequences:
    errors.append("Unexpected sequence numbers")

actual_frequency = 0

if total_sent > 1:
    duration = max(sent_packets.values()) - first_send
    actual_frequency = (total_sent - 1) / duration

round_trip_loss = (
    100 * (total_sent - total_ack) / total_sent
    if total_sent else None
)

data_quality = "OK" if test_completed and not errors else "CHECK"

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
    "test_completed": test_completed,
    "data_quality": data_quality,
    "target_packets": NUMBER_OF_PACKETS,
    "target_frequency_hz": 1 / SEND_INTERVAL,
    "actual_frequency_hz": actual_frequency,
    "ack_timeout_ms": ACK_TIMEOUT * 1000,
    "packets_sent": total_sent,
    "valid_ack_received": total_ack,
    "round_trip_loss_percent": round_trip_loss,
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
print("LAND RANGE TEST RESULTS")
print("=" * 50)

print(f"Test ID: {test_id}")
print(f"Distance: {distance} m")
print(f"Packets sent: {total_sent}")
print(f"Valid ACK received: {total_ack}")
print(f"Actual frequency: {actual_frequency:.3f} Hz")

if round_trip_loss is not None:
    print(f"Round-trip loss: {round_trip_loss:.3f} %")

if valid_rtts:
    print(f"Min RTT: {min(valid_rtts):.3f} ms")
    print(f"Mean RTT: {sum(valid_rtts)/len(valid_rtts):.3f} ms")
    print(f"Max RTT: {max(valid_rtts):.3f} ms")

print(f"Data quality: {data_quality}")

print("\nSaved files:")
print(packet_file)
print(raw_file)
print(metadata_file)

print("\nLand test finished.")
print("You can now stop the Boat logger.")

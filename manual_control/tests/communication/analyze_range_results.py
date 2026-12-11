
import csv
import math
import statistics
from pathlib import Path
from collections import Counter

# --------------------------------------------------
# Configuration
# --------------------------------------------------

RESULTS_DIR = (
    Path(__file__).resolve().parent / "results" / "range"
)

# Preliminary acceptance criteria

MAX_FORWARD_LOSS = 1.0
MAX_ROUND_TRIP_LOSS = 1.0
MAX_MEAN_RTT = 50.0
MAX_P95_RTT = 100.0
MAX_RTT = 200.0
MIN_FREQUENCY = 9.9
MAX_FREQUENCY = 10.1
COMMAND_TIMEOUT_MS = 500.0

# --------------------------------------------------
# Helper functions
# --------------------------------------------------

def read_csv(path):
    with path.open("r", encoding="utf-8", newline="") as file:
        return list(csv.DictReader(file))


def read_metadata(path):
    return {
        row["parameter"]: row["value"]
        for row in read_csv(path)
    }


def percentile(values, p):
    if not values:
        return None

    ordered = sorted(values)
    index = math.ceil(p * len(ordered)) - 1

    return ordered[index]


def percentage(count, total):
    return 100 * count / total if total else None


def format_value(value):
    if isinstance(value, float):
        return f"{value:.3f}"

    if value is None:
        return "N/A"

    return value


# --------------------------------------------------
# Analyze one test
# --------------------------------------------------

def analyze_test(test_id):

    land_file = RESULTS_DIR / f"{test_id}_land_packets.csv"
    boat_file = RESULTS_DIR / f"{test_id}_boat_packets.csv"

    land_meta_file = (
        RESULTS_DIR / f"{test_id}_land_metadata.csv"
    )

    boat_meta_file = (
        RESULTS_DIR / f"{test_id}_boat_metadata.csv"
    )

    required_files = [
        land_file,
        boat_file,
        land_meta_file,
        boat_meta_file
    ]

    missing_files = [
        path.name
        for path in required_files
        if not path.exists()
    ]

    if missing_files:
        print(f"\nSkipping {test_id}: missing files")

        for name in missing_files:
            print(f"  {name}")

        return None

    land_rows = read_csv(land_file)
    boat_rows = read_csv(boat_file)

    land_meta = read_metadata(land_meta_file)
    boat_meta = read_metadata(boat_meta_file)

    errors = []

    # --------------------------------------------------
    # Validate metadata
    # --------------------------------------------------

    for field in [
        "test_id",
        "distance_m",
        "run",
        "environment",
        "obstacles"
    ]:

        if land_meta.get(field) != boat_meta.get(field):
            errors.append(f"Metadata mismatch: {field}")

    if land_meta.get("test_id") != test_id:
        errors.append("Incorrect test ID")

    if land_meta.get("data_quality") != "OK":
        errors.append("Land data quality CHECK")

    if boat_meta.get("data_quality") != "OK":
        errors.append("Boat data quality CHECK")

    target_packets = int(land_meta["target_packets"])

    if target_packets != int(boat_meta["expected_packets"]):
        errors.append("Packet count configuration mismatch")

    # --------------------------------------------------
    # Match sequence numbers
    # --------------------------------------------------

    land_packets = {
        int(row["sequence"]): row
        for row in land_rows
    }

    boat_counts = Counter(
        int(row["sequence"])
        for row in boat_rows
    )

    boat_packets = {}

    for row in boat_rows:

        seq = int(row["sequence"])

        if seq not in boat_packets:
            boat_packets[seq] = row

    sent = set(land_packets)

    received = sent & set(boat_packets)

    tx_confirmed = {
        seq
        for seq, row in land_packets.items()
        if row["land_tx_confirmed"] == "1"
    }

    valid_ack = {
        seq
        for seq, row in land_packets.items()
        if row["ack_within_timeout"] == "1"
    }

    any_ack = {
        seq
        for seq, row in land_packets.items()
        if row["ack_received"] == "1"
    }

    if len(land_rows) != len(sent):
        errors.append("Duplicate Land CSV rows")

    if sent != set(range(1, target_packets + 1)):
        errors.append("Incomplete Land transmission")

    if sent - tx_confirmed:
        errors.append("Missing TX confirmations")

    if set(boat_packets) - sent:
        errors.append("Unexpected Boat sequences")

    if any_ack - received:
        errors.append("ACK without matching Boat RX")

    if len(sent) != int(land_meta["packets_sent"]):
        errors.append("Land packet count mismatch")

    if len(boat_rows) != int(boat_meta["total_received"]):
        errors.append("Boat packet count mismatch")

    # --------------------------------------------------
    # Packet loss
    # --------------------------------------------------

    forward_missing = sent - received

    round_trip_missing = sent - valid_ack

    ack_missing_after_rx = received - valid_ack

    late_or_invalid_ack = any_ack - valid_ack

    forward_loss = percentage(
        len(forward_missing), len(sent)
    )

    round_trip_loss = percentage(
        len(round_trip_missing), len(sent)
    )

    conditional_ack_loss = percentage(
        len(ack_missing_after_rx), len(received)
    )

    # --------------------------------------------------
    # Duplicate packets
    # --------------------------------------------------

    boat_duplicates = sum(
        max(0, count - 1)
        for count in boat_counts.values()
    )

    ack_duplicates = sum(
        int(row["ack_duplicates"])
        for row in land_rows
    )

    tx_duplicates = sum(
        int(row["tx_duplicates"])
        for row in land_rows
    )

    if tx_duplicates:
        errors.append("Duplicate TX confirmations")

    # --------------------------------------------------
    # RTT statistics
    # --------------------------------------------------

    rtt_by_sequence = {
        seq: float(land_packets[seq]["rtt_ms"])
        for seq in valid_ack
    }

    rtt_values = list(rtt_by_sequence.values())

    min_rtt = min(rtt_values) if rtt_values else None

    max_rtt = max(rtt_values) if rtt_values else None

    mean_rtt = (
        statistics.mean(rtt_values)
        if rtt_values else None
    )

    median_rtt = (
        statistics.median(rtt_values)
        if rtt_values else None
    )

    p95_rtt = percentile(rtt_values, 0.95)

    std_rtt = (
        statistics.pstdev(rtt_values)
        if rtt_values else None
    )

    jitter_values = []

    for seq in sorted(valid_ack):

        if seq - 1 in rtt_by_sequence:

            jitter_values.append(
                abs(
                    rtt_by_sequence[seq]
                    - rtt_by_sequence[seq - 1]
                )
            )

    mean_jitter = (
        statistics.mean(jitter_values)
        if jitter_values else None
    )

    # --------------------------------------------------
    # Boat receive gaps
    # --------------------------------------------------

    rx_gaps = []

    for previous, current in zip(
        boat_rows, boat_rows[1:]
    ):

        previous_time = int(
            previous["boat_receive_time_us"]
        )

        current_time = int(
            current["boat_receive_time_us"]
        )

        gap_ms = (
            (current_time - previous_time) % 2**32
        ) / 1000

        rx_gaps.append((
            gap_ms,
            int(previous["sequence"]),
            int(current["sequence"])
        ))

    max_gap_entry = (
        max(rx_gaps, key=lambda gap: gap[0])
        if rx_gaps else None
    )

    min_rx_gap = (
        min(gap[0] for gap in rx_gaps)
        if rx_gaps else None
    )

    mean_rx_gap = (
        statistics.mean(gap[0] for gap in rx_gaps)
        if rx_gaps else None
    )

    max_rx_gap = (
        max_gap_entry[0] if max_gap_entry else None
    )

    timeout_gaps = sum(
        gap[0] >= COMMAND_TIMEOUT_MS
        for gap in rx_gaps
    )

    # --------------------------------------------------
    # Longest consecutive missing packet sequence
    # --------------------------------------------------

    longest_missing = 0
    current_missing = 0

    for seq in range(1, target_packets + 1):

        if seq in forward_missing:
            current_missing += 1

            longest_missing = max(
                longest_missing,
                current_missing
            )

        else:
            current_missing = 0

    # --------------------------------------------------
    # Acceptance criteria
    # --------------------------------------------------

    actual_frequency = float(
        land_meta["actual_frequency_hz"]
    )

    checks = {
        "forward_loss": (
            forward_loss is not None
            and forward_loss <= MAX_FORWARD_LOSS
        ),

        "round_trip_loss": (
            round_trip_loss is not None
            and round_trip_loss <= MAX_ROUND_TRIP_LOSS
        ),

        "mean_rtt": (
            mean_rtt is not None
            and mean_rtt <= MAX_MEAN_RTT
        ),

        "p95_rtt": (
            p95_rtt is not None
            and p95_rtt <= MAX_P95_RTT
        ),

        "max_rtt": (
            max_rtt is not None
            and max_rtt <= MAX_RTT
        ),

        "frequency": (
            MIN_FREQUENCY
            <= actual_frequency
            <= MAX_FREQUENCY
        ),

        "duplicates": (
            boat_duplicates == 0
            and ack_duplicates == 0
        ),

        "receive_gaps": (
            max_rx_gap is not None
            and timeout_gaps == 0
        )
    }

    data_quality = "CHECK" if errors else "OK"

    if errors:
        status = "INVALID"

    elif all(checks.values()):
        status = "PASS"

    else:
        status = "FAIL"

    # --------------------------------------------------
    # Save combined packet results
    # --------------------------------------------------

    combined_file = (
        RESULTS_DIR / f"{test_id}_combined_packets.csv"
    )

    with combined_file.open(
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

        for seq in sorted(sent):

            land = land_packets[seq]
            boat = boat_packets.get(seq, {})

            writer.writerow([
                seq,
                land["send_time_s"],
                land["land_tx_confirmed"],
                int(seq in received),
                boat.get("boat_receive_time_us", ""),
                boat.get("boat_receive_count", ""),
                land["ack_received"],
                land["ack_within_timeout"],
                land["rtt_ms"],
                max(0, boat_counts[seq] - 1),
                land["ack_duplicates"]
            ])

    # --------------------------------------------------
    # Test summary
    # --------------------------------------------------

    summary = {
        "test_id": test_id,
        "distance_m": float(land_meta["distance_m"]),
        "run": int(land_meta["run"]),
        "environment": land_meta["environment"],
        "obstacles": land_meta["obstacles"],
        "target_packets": target_packets,
        "packets_sent": len(sent),
        "land_tx_confirmed": len(tx_confirmed),
        "boat_packets_received": len(received),
        "valid_ack_received": len(valid_ack),
        "forward_packets_missing": len(forward_missing),
        "round_trip_packets_missing": len(round_trip_missing),
        "ack_missing_after_boat_rx": len(ack_missing_after_rx),
        "late_or_invalid_ack": len(late_or_invalid_ack),
        "forward_loss_percent": forward_loss,
        "round_trip_loss_percent": round_trip_loss,
        "conditional_ack_loss_percent": conditional_ack_loss,
        "boat_duplicates": boat_duplicates,
        "ack_duplicates": ack_duplicates,
        "actual_frequency_hz": actual_frequency,
        "rtt_samples": len(rtt_values),
        "min_rtt_ms": min_rtt,
        "mean_rtt_ms": mean_rtt,
        "median_rtt_ms": median_rtt,
        "p95_rtt_ms": p95_rtt,
        "max_rtt_ms": max_rtt,
        "std_rtt_ms": std_rtt,
        "mean_jitter_ms": mean_jitter,
        "min_rx_gap_ms": min_rx_gap,
        "mean_rx_gap_ms": mean_rx_gap,
        "max_rx_gap_ms": max_rx_gap,
        "rx_gaps_ge_500_ms": timeout_gaps,
        "longest_consecutive_missing": longest_missing,
        "data_quality": data_quality,
        "status": status,
        "failed_criteria": "; ".join(
            name for name, passed in checks.items()
            if not passed
        ),
        "errors": "; ".join(errors)
    }

    summary_file = (
        RESULTS_DIR / f"{test_id}_combined_summary.csv"
    )

    with summary_file.open(
        "w", newline="", encoding="utf-8"
    ) as file:

        writer = csv.writer(file)
        writer.writerow(["parameter", "value"])
        writer.writerows(summary.items())

    # --------------------------------------------------
    # Print results
    # --------------------------------------------------

    print("\n" + "=" * 60)
    print(f"RANGE TEST: {test_id}")
    print("=" * 60)

    for name, value in summary.items():
        print(f"{name}: {format_value(value)}")

    if max_gap_entry:

        print(
            f"\nMaximum RX gap between sequences "
            f"{max_gap_entry[1]} and {max_gap_entry[2]}"
        )

    if forward_missing:
        print(
            "Missing forward sequences:",
            sorted(forward_missing)
        )

    if ack_missing_after_rx:
        print(
            "Missing valid ACK after Boat RX:",
            sorted(ack_missing_after_rx)
        )

    print("\nAcceptance criteria:")

    for name, passed in checks.items():
        print(f"  {name}: {'PASS' if passed else 'FAIL'}")

    print(f"\nFinal status: {status}")

    return summary


# --------------------------------------------------
# Main program
# --------------------------------------------------

print("\nHMS NEMO - RANGE TEST ANALYSIS")
print("=" * 60)

if not RESULTS_DIR.exists():
    raise SystemExit("No range test results found.")

test_ids = sorted({
    path.name.removesuffix("_land_packets.csv")
    for path in RESULTS_DIR.glob("*_land_packets.csv")
} | {
    path.name.removesuffix("_boat_packets.csv")
    for path in RESULTS_DIR.glob("*_boat_packets.csv")
})

if not test_ids:
    raise SystemExit("No test files found.")

all_results = []

for test_id in test_ids:

    result = analyze_test(test_id)

    if result is not None:
        all_results.append(result)

# --------------------------------------------------
# Save overview of all tests
# --------------------------------------------------

if all_results:

    all_results.sort(
        key=lambda row: (
            row["distance_m"],
            row["run"],
            row["test_id"]
        )
    )

    overview_file = RESULTS_DIR / "range_test_overview.csv"

    with overview_file.open(
        "w", newline="", encoding="utf-8"
    ) as file:

        writer = csv.DictWriter(
            file,
            fieldnames=list(all_results[0].keys())
        )

        writer.writeheader()
        writer.writerows(all_results)

    print("\n" + "=" * 60)
    print("ALL RANGE TESTS")
    print("=" * 60)

    for result in all_results:

        print(
            f"{result['test_id']} | "
            f"{result['distance_m']} m | "
            f"Forward loss: "
            f"{format_value(result['forward_loss_percent'])}% | "
            f"Mean RTT: "
            f"{format_value(result['mean_rtt_ms'])} ms | "
            f"{result['status']}"
        )

    print(f"\nOverview saved to: {overview_file}")

else:
    print("\nNo complete test pairs available.")

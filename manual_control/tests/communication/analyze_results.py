import csv
from pathlib import Path

RESULTS_DIR = Path(__file__).resolve().parent / "results"

TEST_IDS = [
    "20261211_130949",
    "20261211_131541",
    "20261211_132052"
]

for run, test_id in enumerate(TEST_IDS, start=1):

    file_path = RESULTS_DIR / f"{test_id}_packets.csv"

    with file_path.open("r", encoding="utf-8") as file:
        rows = list(csv.DictReader(file))

    received = [
        row for row in rows
        if row["boat_received"] == "1"
    ]

    gaps = []

    for previous, current in zip(received, received[1:]):

        previous_time = int(previous["boat_receive_time_us"])
        current_time = int(current["boat_receive_time_us"])

        gap_ms = ((current_time - previous_time) % 2**32) / 1000

        gaps.append((
            gap_ms,
            previous["sequence"],
            current["sequence"]
        ))

    print(f"\nRUN {run} - {test_id}")
    print("-" * 40)

    if not gaps:
        print("Not enough received packets.")
        continue

    max_gap = max(gaps, key=lambda gap: gap[0])

    print(f"Received packets: {len(received)}")
    print(f"Min RX gap: {min(g[0] for g in gaps):.3f} ms")
    print(f"Mean RX gap: {sum(g[0] for g in gaps) / len(gaps):.3f} ms")
    print(f"Max RX gap: {max_gap[0]:.3f} ms")
    print(f"Max gap between packets: {max_gap[1]} and {max_gap[2]}")
    print(f"Gaps >= 500 ms: {sum(g[0] >= 500 for g in gaps)}")
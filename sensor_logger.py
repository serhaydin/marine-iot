import csv
from datetime import datetime
from pathlib import Path
from time import monotonic

import serial

PORT = "COM7"
BAUD_RATE = 115200
RECORD_SECONDS = 30
HEADER = ("elapsed_ms", "water_adc", "temperature_c", "humidity_pct")

filename = f"sensor-test-{datetime.now():%Y%m%d-%H%M%S}.csv"
output_path = Path(filename)
row_count = 0

try:
    with serial.Serial(PORT, BAUD_RATE, timeout=1) as connection:
        with output_path.open("x", newline="", encoding="utf-8") as csv_file:
            writer = csv.writer(csv_file)
            writer.writerow(HEADER)

            print("Kayıt başladı. İlk 10 saniye sensörleri sabit tut.")
            deadline = monotonic() + RECORD_SECONDS

            while monotonic() < deadline:
                raw_line = connection.readline()
                if not raw_line.endswith(b"\n"):
                    continue

                line = raw_line.decode("ascii", errors="replace").strip()
                fields = line.split(",")

                # Başlık ve ESP32'nin açılış mesajlarını atla.
                if len(fields) != 4 or not (
                    fields[0].isdigit() and fields[1].isdigit()
                ):
                    continue

                writer.writerow(fields)
                row_count += 1
                print(line)

except serial.SerialException as error:
    raise SystemExit(f"{PORT} seri port hatası: {error}")

print(f"{row_count} ölçüm kaydedildi: {output_path.resolve()}")
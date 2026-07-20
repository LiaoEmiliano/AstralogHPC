import paho.mqtt.client as mqtt
import ssl
import uuid
import time
import argparse
import os
import sys
import signal

# --- MISSION CONFIGURATION ---
BROKER_URL = "fb2fb70e5df845aaa8ac44ead8e3c5e1.s1.eu.hivemq.cloud"
PORT = 8883
TOPIC = "esa/astralog/telemetry"
USER = "students"
PASSWORD = "Listeningstuff26"
OUTPUT_DIR = "collector_output"

class TelemetryCollector:
    def __init__(self, mode, limit, sequence_period=100):
        self.mode = mode  # 'count' or 'time'
        self.limit = limit
        self.buffer = []
        self.last_flush_time = time.time() * 1000 # ms
        self.sequence_number = 0
        self.sequence_period = sequence_period

    def flush(self):
        if not self.buffer:
            return
        
        if not os.path.exists(OUTPUT_DIR):
            os.makedirs(OUTPUT_DIR)
        
        timestamp = int(time.time())
        seq_num = self.sequence_number % self.sequence_period
        filename = os.path.join(OUTPUT_DIR, f"raw_data_{timestamp}_{seq_num:04d}.txt")
        self.sequence_number += 1
        
        with open(filename, "w") as f:
            f.write("\n".join(self.buffer))
        
        print(f"### Buffered data saved to {filename} ({len(self.buffer)} messages)", file=sys.stderr)
        self.buffer = []
        self.last_flush_time = time.time() * 1000

    def handle_message(self, payload):
        # Stream mode: forward each raw packet straight to stdout, one JSON
        # object per line, so a downstream consumer (the C++ engine) can read
        # it from stdin in real time. Nothing is buffered or written to disk.
        if self.mode == "stream":
            sys.stdout.write(payload.replace("\n", " ") + "\n")
            sys.stdout.flush()
            return

        self.buffer.append(payload)
        current_time = time.time() * 1000

        if self.mode == "count" and len(self.buffer) >= self.limit:
            self.flush()
        elif self.mode == "time" and (current_time - self.last_flush_time) >= self.limit:
            self.flush()

def on_connect(client, userdata, flags, rc, properties=None):
    if rc == 0:
        print(f"CONNECTED to {BROKER_URL}", file=sys.stderr)
        client.subscribe(TOPIC)
    else:
        print(f"CONNECTION ERROR: {rc}", file=sys.stderr)

def on_message(client, userdata, msg):
    raw_payload = msg.payload.decode('utf-8')
    collector = userdata['collector']
    collector.handle_message(raw_payload)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="AstraLog Telemetry Collector")
    parser.add_argument("--mode", choices=["count", "time", "stream"], required=True,
                        help="Accumulation mode: 'count'/'time' buffer to files, "
                             "'stream' forwards each packet to stdout in real time")
    parser.add_argument("--limit", type=int, default=0,
                        help="Messages count or time interval in ms (ignored in stream mode)")
    parser.add_argument("--seq-period", type=int, default=100, help="Sequence number period (default: 100)")
    args = parser.parse_args()

    if args.mode in ("count", "time") and args.limit <= 0:
        parser.error(f"--limit must be a positive integer for --mode {args.mode}")

    collector = TelemetryCollector(args.mode, args.limit, args.seq_period)
    client_id = f"Station_{uuid.uuid4().hex[:6]}"

    try:
        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=client_id, protocol=mqtt.MQTTv5, userdata={'collector': collector})
    except:
        client = mqtt.Client(client_id=client_id, protocol=mqtt.MQTTv5, userdata={'collector': collector})

    client.username_pw_set(USER, PASSWORD)
    client.tls_set_context(ssl.create_default_context())
    client.on_connect = on_connect
    client.on_message = on_message

    def shutdown(_signum, _frame):
        print("### Disconnecting from MQTT...", file=sys.stderr)
        try:
            client.disconnect()
        except Exception:
            pass
        try:
            client.loop_stop()
        except Exception:
            pass
        sys.exit(0)

    signal.signal(signal.SIGINT, shutdown)
    signal.signal(signal.SIGTERM, shutdown)

    print(f"### Starting {args.mode}-based receiver (Limit: {args.limit})", file=sys.stderr)
    client.connect(BROKER_URL, PORT)
    client.loop_forever()
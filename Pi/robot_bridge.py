#!/usr/bin/env python3
"""Sumoos robot bridge for a Raspberry Pi mounted on the manually controlled Zumo 32U4.

    gateway on the laptop --MQTT/Wi-Fi--> THIS PROGRAM --USB serial--> Zumo 32U4 (Arduino/Zumo32U4)

It subscribes to sumoos/<ROBOT_ID>/command and validates every message with the SAME rules as the
Docker simulator (simulation/robot/model.py): not retained, version 1, robot id, session handshake,
increasing sequence, ttl/expiry, motor range. Only fresh valid commands are forwarded to the Zumo as
    DRIVE,<left>,<right>     or     STOP       (115200 8N1, LF terminated, -100..100)
An old drive command is never repeated: when no fresh valid one arrives for 250 ms (the model's
watchdog), this program sends STOP. The Zumo firmware has its own 250 ms watchdog as well.
Losing the broker, the Wi-Fi or the USB cable stops the robot and needs a new "stop" handshake.

Settings come from environment variables or from bridge.env next to this file (see bridge.env.example).
"""
import collections
import json
import os
import sys
import threading
import time
from pathlib import Path

import paho.mqtt.client as mqtt
import serial

# reuse the simulator's validation model, so the real bridge and the tested simulator cannot drift apart
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "simulation" / "robot"))
from model import Robot  # noqa: E402


def load_env_file(path):
    if not path.exists():
        return
    for raw in path.read_text(encoding="utf-8").splitlines():
        raw = raw.strip()
        if not raw or raw.startswith("#") or "=" not in raw:
            continue
        key, value = raw.split("=", 1)
        os.environ.setdefault(key.strip(), value.strip())


load_env_file(Path(__file__).with_name("bridge.env"))

BROKER_HOST = os.environ.get("BROKER_HOST", "")
BROKER_PORT = int(os.environ.get("BROKER_PORT", "1883"))
MQTT_USERNAME = os.environ.get("MQTT_USERNAME", "")
MQTT_PASSWORD = os.environ.get("MQTT_PASSWORD", "")
ROBOT_ID = os.environ.get("ROBOT_ID", "bot-2")
SERIAL_PORT = os.environ.get("SERIAL_PORT", "/dev/ttyACM0")
SERIAL_BAUD = 115200
IGNORE_EXPIRY = os.environ.get("IGNORE_EXPIRY", "0") == "1"
CLOCK_OFFSET_MS = float(os.environ.get("CLOCK_OFFSET_MS", "0"))
# AUTO_CLOCK=1 (default): the laptop's and the Pi's clocks never agree exactly, and the difference drifts by tens
# of ms. The bridge estimates it as the smallest "age" seen in the last CLOCK_WINDOW_S seconds, so the age it checks
# is the real delay on top of the best case (+ CLOCK_MARGIN_MS). A command that is really late is still rejected.
AUTO_CLOCK = os.environ.get("AUTO_CLOCK", "1") == "1"
CLOCK_MARGIN_MS = float(os.environ.get("CLOCK_MARGIN_MS", "20"))
CLOCK_WINDOW_S = float(os.environ.get("CLOCK_WINDOW_S", "10"))
# RESUME_AFTER_TIMEOUT=1: after the 250 ms watchdog stopped the robot (a Wi-Fi hiccup), it drives again by itself once
# RESUME_COMMANDS fresh drive commands of the SAME session with rising sequence numbers arrive in a row. It does NOT
# apply to anything else: a new session, a broker/USB loss or an invalid command still need a new "stop" handshake.
RESUME_AFTER_TIMEOUT = os.environ.get("RESUME_AFTER_TIMEOUT", "0") == "1"
RESUME_COMMANDS = int(os.environ.get("RESUME_COMMANDS", "3"))

if not BROKER_HOST:
    sys.exit("Set BROKER_HOST (the laptop's LAN IP) in bridge.env, see bridge.env.example")

robot = Robot(ROBOT_ID)
lock = threading.Lock()
last_sent_drive = False   # the Zumo is running on a DRIVE we forwarded
last_log = 0.0
clock_samples = collections.deque()   # (monotonic time, raw age in ms) of recent commands
late_dropped = 0
resume_fresh = 0   # fresh drive commands in a row while waiting to resume after a timeout


def log(message):
    print(time.strftime("%H:%M:%S"), message, flush=True)


class ZumoLink:
    """USB serial to the Zumo. Reconnects by itself; every failure means 'not sent'."""

    def __init__(self, path, baud):
        self.path, self.baud = path, baud
        self.port = None
        self.last_try = 0.0

    def ensure(self):
        if self.port is not None:
            return True
        if time.monotonic() - self.last_try < 2:
            return False
        self.last_try = time.monotonic()
        try:
            self.port = serial.Serial(self.path, self.baud, timeout=0, write_timeout=0.1)
            log(f"Zumo connected on {self.path}")
            return True
        except (serial.SerialException, OSError):
            return False

    def send(self, line):
        if not self.ensure():
            return False
        try:
            self.port.write((line + "\n").encode("ascii"))
            return True
        except (serial.SerialException, OSError):
            log("Zumo link lost")
            try:
                self.port.close()
            except OSError:
                pass
            self.port = None
            return False


link = ZumoLink(SERIAL_PORT, SERIAL_BAUD)


def forward():
    """Send the robot's current state to the Zumo. Call with the lock held."""
    global last_sent_drive
    driving = robot.reason == "drive"
    line = f"DRIVE,{robot.left},{robot.right}" if driving else "STOP"
    sent = link.send(line)
    if driving and not sent:
        robot.stop("zumo link down")          # cannot reach the Zumo: do not stay 'driving'
        driving = False
    last_sent_drive = driving


def on_connect(client, userdata, flags, reason, properties):
    with lock:
        robot.stop("broker connected; stop handshake required")
        forward()
    if reason.is_failure:
        log(f"Broker refused the connection: {reason}")
        return
    client.subscribe(f"sumoos/{ROBOT_ID}/command", qos=0)
    log(f"Connected to broker {BROKER_HOST}:{BROKER_PORT}, listening on sumoos/{ROBOT_ID}/command")


def on_disconnect(client, userdata, flags, reason, properties):
    with lock:
        robot.stop("broker disconnected")
        forward()
    log("Broker disconnected: robot stopped")


def on_message(client, userdata, message):
    global last_log, late_dropped, resume_fresh
    with lock:
        try:
            payload = json.loads(message.payload)
            robot.tick()                           # makes robot.reason current (a watchdog stop shows as "command timeout")
            resumable = RESUME_AFTER_TIMEOUT and not robot.ready and robot.reason == "command timeout"
            wall = time.time() * 1000 + CLOCK_OFFSET_MS
            sent_ms = payload.get("sentAtUnixMs") if isinstance(payload, dict) else None
            if AUTO_CLOCK and isinstance(sent_ms, (int, float)) and not isinstance(sent_ms, bool):
                now_mono = time.monotonic()
                raw_age = time.time() * 1000 - sent_ms
                clock_samples.append((now_mono, raw_age))
                while clock_samples and now_mono - clock_samples[0][0] > CLOCK_WINDOW_S:
                    clock_samples.popleft()
                best = min(a for _, a in clock_samples)
                wall = sent_ms + (raw_age - best) + CLOCK_MARGIN_MS
                ttl = payload.get("ttlMs")
                if isinstance(ttl, int) and wall - sent_ms >= ttl and (robot.ready or resumable):
                    resume_fresh = 0
                    # a command that was really delayed in the network: do not forward it, but do not
                    # stop the robot for it either; the 250 ms watchdog stops it if nothing fresh follows
                    late_dropped += 1
                    if time.monotonic() - last_log > 1:
                        last_log = time.monotonic()
                        log(f"dropped a late command (delay {wall - sent_ms:.0f} ms over the best case; {late_dropped} so far)")
                    return
            if IGNORE_EXPIRY and isinstance(payload, dict) and isinstance(payload.get("sentAtUnixMs"), (int, float)):
                wall = payload["sentAtUnixMs"]     # age = 0: bench test only
            if resumable and isinstance(payload, dict) and not message.retain:
                seq = payload.get("sequence")
                age_ms = wall - sent_ms if isinstance(sent_ms, (int, float)) and not isinstance(sent_ms, bool) else None
                ttl = payload.get("ttlMs")
                if (payload.get("command") == "drive" and payload.get("sessionId") == robot.session
                        and type(seq) is int and seq > robot.sequence and type(ttl) is int and 0 < ttl <= 250
                        and age_ms is not None and 0 <= age_ms < ttl):
                    resume_fresh += 1
                    if resume_fresh < RESUME_COMMANDS:
                        return                     # still waiting: nothing is forwarded, the Zumo stays stopped
                    robot.ready = True             # same session, fresh and in order: the robot may drive again
                    robot.reason = "stopped"
                    resume_fresh = 0
                    log(f"resumed after a timeout (session {robot.session[:6]}, seq {seq})")
                else:
                    resume_fresh = 0               # anything else is handled by the normal rules below
            else:
                resume_fresh = 0
            before = (robot.reason, robot.session[:6], robot.sequence)
            if not robot.apply(payload, retained=message.retain, wall=wall):
                # the FIRST rejection after a good period is the interesting one: always log it
                first = before[0] in ("drive", "stopped")
                if first or time.monotonic() - last_log > 1:
                    last_log = time.monotonic()
                    d = payload if isinstance(payload, dict) else {}
                    sent = d.get("sentAtUnixMs")
                    age = f"{wall - sent:.0f} ms" if isinstance(sent, (int, float)) else "n/a"
                    log(f"rejected a command (age {age}, command {d.get('command')}, seq {d.get('sequence')}, "
                        f"session {str(d.get('sessionId'))[:6]}); before: state '{before[0]}', session {before[1]}, "
                        f"last seq {before[2]}; a new stop is needed")
        except (ValueError, UnicodeDecodeError):
            robot.stop("invalid JSON")
        forward()


def main():
    log(f"Sumoos bridge for {ROBOT_ID}; expiry check {'OFF (bench test)' if IGNORE_EXPIRY else 'on'}")
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=f"sumoos-pi-{ROBOT_ID}-{os.getpid()}")
    if MQTT_USERNAME:
        client.username_pw_set(MQTT_USERNAME, MQTT_PASSWORD)
    client.on_connect = on_connect
    client.on_disconnect = on_disconnect
    client.on_message = on_message
    client.reconnect_delay_set(1, 3)
    client.connect_async(BROKER_HOST, BROKER_PORT, keepalive=10)
    client.loop_start()
    try:
        while True:
            with lock:
                robot.tick()                       # 250 ms without a fresh drive -> stop
                if last_sent_drive and robot.reason != "drive":
                    log(f"watchdog: {robot.reason}; sending STOP to the Zumo")
                    forward()                      # tell the Zumo to STOP now
            link.ensure()
            time.sleep(0.02)
    except KeyboardInterrupt:
        pass
    finally:
        with lock:
            robot.stop("shutdown")
            forward()
        client.disconnect()
        client.loop_stop()


if __name__ == "__main__":
    main()

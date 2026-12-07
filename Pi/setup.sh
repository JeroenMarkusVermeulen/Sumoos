#!/usr/bin/env bash
# One-shot setup for a fresh Raspberry Pi OS: run ON THE PI after copying Pi/ and simulation/robot to ~/Sumoos/
#   bash ~/Sumoos/Pi/setup.sh
# Installs Python deps, a local Mosquitto broker (user sumoos / password below) and the sumoos-bridge service.
set -euo pipefail

MQTT_USER="${MQTT_USER:-sumoos}"
MQTT_PASS="${MQTT_PASS:-test1234}"
ROBOT_ID="${ROBOT_ID:-bot-2}"
CLOCK_OFFSET="${CLOCK_OFFSET_MS:-20}"
DIR="$HOME/Sumoos/Pi"

[ -f "$DIR/robot_bridge.py" ] || { echo "Missing $DIR/robot_bridge.py (copy Pi/ first)"; exit 1; }
[ -f "$HOME/Sumoos/simulation/robot/model.py" ] || { echo "Missing ~/Sumoos/simulation/robot/model.py (copy simulation/robot first)"; exit 1; }

sudo apt update
sudo apt install -y python3-pip python3-venv mosquitto

cd "$DIR"
python3 -m venv .venv
. .venv/bin/activate
pip install -r requirements.txt

# local broker
sudo mosquitto_passwd -b -c /etc/mosquitto/passwd "$MQTT_USER" "$MQTT_PASS"
sudo chown mosquitto:mosquitto /etc/mosquitto/passwd
sudo chmod 640 /etc/mosquitto/passwd
printf 'listener 1883 0.0.0.0\nallow_anonymous false\npassword_file /etc/mosquitto/passwd\n' | sudo tee /etc/mosquitto/conf.d/sumoos.conf >/dev/null
sudo systemctl enable mosquitto
sudo systemctl restart mosquitto

# bridge settings
cat > "$DIR/bridge.env" <<EOF
BROKER_HOST=localhost
BROKER_PORT=1883
MQTT_USERNAME=$MQTT_USER
MQTT_PASSWORD=$MQTT_PASS
ROBOT_ID=$ROBOT_ID
SERIAL_PORT=/dev/ttyACM0
IGNORE_EXPIRY=0
AUTO_CLOCK=1
RESUME_AFTER_TIMEOUT=1
RESUME_COMMANDS=3
CLOCK_OFFSET_MS=$CLOCK_OFFSET
EOF

# bridge service (starts at boot)
sudo tee /etc/systemd/system/sumoos-bridge.service >/dev/null <<EOF
[Unit]
Description=Sumoos robot bridge
After=network-online.target mosquitto.service
Wants=network-online.target

[Service]
User=$USER
WorkingDirectory=$DIR
ExecStart=$DIR/.venv/bin/python $DIR/robot_bridge.py
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
EOF
sudo systemctl daemon-reload
sudo systemctl enable --now sumoos-bridge

sleep 3
echo "--- broker: $(systemctl is-active mosquitto), bridge: $(systemctl is-active sumoos-bridge)"
journalctl -u sumoos-bridge -n 5 --no-pager
echo "Pi IP: $(hostname -I)"

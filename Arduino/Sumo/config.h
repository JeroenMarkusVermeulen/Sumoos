#pragma once

// --- USB serial to the laptop (must match dotnet/docs/protocol.md and the gateway's appsettings.json) ---
const uint32_t SERIAL_BAUD = 115200;

// --- Carrier ---
const bool USE_CASE = true;                       // false if the Carrier is used without the case
const uint8_t STOP_PAD = 255;                      // 255 = no STOP pad (pads fired by themselves while holding the board); use the dashboard STOP MOTORS button
const uint16_t ARM_HOLD_MS = 400;                // hold the ARM pad this long, and nothing else may be touched, so a grip cannot arm the robot
//const uint8_t STOP_PAD_OLD = 2;                     // TOUCH0..TOUCH4 (labelled 00..04 on the board)
const uint8_t ARM_PAD = 4;
const uint16_t STOP_HOLD_MS = 600;                // hold the STOP pad this long (a brush with a finger is ignored)
// STOP_PAD = 255 switches the STOP pad off completely: the robot still stops when you level the board
// (DRIVE 0,0), and the dashboard has its STOP MOTORS button.
const uint8_t ROBOT_LABEL = 2;                   // only shown on the screen ("Bot 2")

// --- Driving ---
const int8_t MAX_SPEED = 100;                     // DRIVE values are -MAX_SPEED..MAX_SPEED (the gateway applies its own speed limit on top)
const uint16_t DRIVE_INTERVAL_MS = 50;            // the gateway needs fresh input every 50 ms (it disarms after 250 ms)

// --- Control mode ---
// true: drive with the touch pads while you HOLD them (release = stop), no tilt at all.
//   PAD_LEFT / PAD_FORWARD / PAD_BACK / PAD_RIGHT below, ARM_PAD arms. There is no STOP pad: releasing stops.
// false: drive by tilting the board (settings further down)
const bool CONTROL_PADS = false;
const uint8_t PAD_LEFT = 0;                       // turn left on the spot
const uint8_t PAD_FORWARD = 1;
const uint8_t PAD_BACK = 2;
const uint8_t PAD_RIGHT = 3;                      // turn right on the spot
const int8_t PAD_SPEED = 60;                      // forward/back speed, -100..100 scale (the gateway limit applies on top)
const int8_t PAD_TURN_SPEED = 50;                 // speed of each track when turning on the spot

// --- Tilt control (the Carrier's accelerometer, values in g) ---
// false: "no movement" = the board lying flat. It is measured once at power-up/reset, so put the board FLAT on a
//        table when you plug it in or press reset (do not hold it).
// true:  "no movement" = whatever pose you hold when you touch ARM (comfortable in the hand, but the robot
//        drives off if you then put the board down flat).
const bool ZERO_AT_ARM = false;
const float TILT_DEADZONE = 0.15f;                // below this tilt = no movement (bigger = steadier standing still)
const float TILT_FULL = 0.50f;                    // at this tilt = full speed (smaller = needs less tilt)
const bool TILT_FORWARD_IS_Y = false;             // false: tilting along X is forward/back, true: along Y
const bool TILT_INVERT_FORWARD = false;           // flip if "tilt forward" drives backwards
const bool TILT_INVERT_TURN = false;              // flip if "tilt right" turns left

// --- Wi-Fi (the Carrier also sends the same lines over TCP to the laptop's gateway) ---
const bool USE_WIFI = true;                       // false = USB serial only, exactly as before
const char WIFI_SSID[] = "vbuiPhone";             // 2.4 GHz network the laptop is on too (iPhone: "Maximize Compatibility")
const char WIFI_PASS[] = "55555555";
const uint16_t TCP_PORT = 5000;                   // dashboard "Arduino USB port" field: tcp:<IP shown on the screen>:5000

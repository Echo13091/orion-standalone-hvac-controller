# Orion Standalone HVAC Controller

Local-first ESP32-S3 HVAC controller.

Built to follow the same architecture style as Orion Standalone Irrigation Controller.

## Goals

- Setup hotspot
- Local web UI
- REST API
- Relay safety layer
- Sensor fault handling
- Persistent configuration
- Optional Wi-Fi onboarding
- No Raspberry Pi required
- No cloud dependency

## Current target

ESP32-S3 with DHT11/DHT22 sensor and HVAC relay outputs:

- Y1 cool stage 1
- Y2 cool stage 2
- W1 heat stage 1
- W2 heat stage 2
- G fan

## First-time setup

Each controller needs its own setup password before it brings up the setup hotspot or the local admin UI. The installer sets that password on the serial console, and the controller stores it on the unit.

The setup password is the WPA2 passphrase for the hotspot. The admin UI is served only on that hotspot.

Connect a serial console at 115200 baud, 8 data bits, no parity, and 1 stop bit. Open the console before generating a password so you can record it.

Commands:

- `SET <password>` stores a password you choose and starts the hotspot.
- `GENERATE` creates a random 20-character password and prints it on this console.
- `ACK` confirms you recorded a generated password. Until this arrives, the controller prints that password on each boot. After `ACK`, it stops printing the password.
- `SHOW` prints the generated password again. This works only before `ACK`.
- `STATUS` reports whether setup is complete, without the password.
- `HELP` lists the commands.

Password rules:

- 12 to 63 characters.
- Printable characters only, with no spaces.
- At least three of uppercase letters, lowercase letters, digits, and symbols.
- Rejected: common passwords, the same character four times in a row, a password that matches the device name or the hotspot name, and the retired shared setup password.

`GENERATE` uses a label-friendly alphabet and leaves out `0`, `O`, `o`, `1`, `I`, and `l`. Copy a generated password onto the unit label, then send `ACK`. The hotspot stays off until then. `SET` starts the hotspot as soon as the password is accepted.

After the hotspot is up:

- SSID: `Orion-HVAC-Setup`
- URL: http://192.168.4.1

The setup network name is the same on every unit. Set up one controller at a time.

To replace the password, connect over serial and send `SET <password>` or `GENERATE` again. `GENERATE` turns the hotspot off until the next `ACK`. Keep physical access to the serial port limited. Serial access can set a new password.

A serial log captured before `ACK` contains the generated password. Store that log with the same care as the password.

Units that were installed with the retired shared setup password need a new unique password after this firmware is loaded. On boot the controller leaves the hotspot off until setup is finished. Treat the retired password as compromised on every deployed unit, and set a different password on each unit.

That retired password remains in the git history of this repository. The history was not rewritten.

## Secrets

Keep passwords, tokens, and keys out of this repository. Local secret headers such as `secrets.h` and `wifi_secrets.h` are gitignored.

## Safety model

Initial safety goals:

- All relays off at boot
- Startup safety delay
- Heat/cool changeover lockout
- Minimum compressor runtime
- Minimum compressor off delay
- Sensor fault blocks automatic control
- Manual emergency stop
- One HVAC mode active at a time

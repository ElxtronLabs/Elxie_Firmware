# ELXIE robot firmware build and flash guide

The robot has three firmware builds. Choose the build for the feature you want to use or test, then upload it to the robot’s ESP32-S3 over USB. The remote has its own firmware project under `firmware/remote`.

## 1. Choose a build

| Environment | Use it for | What runs on the robot | What survives reboot |
|---|---|---|---|
| `esp32s3_dev` | Normal robot operation and testing real profiles | The OLED menu, physical remote, Free Ride, Blocks, and the four Adventure 1 missions: Zoom Zoom, Go & Stop, Park in Garage, and Special Delivery. An already-linked card can select its child. Adventure missions use the active linked profile. | The onboard profile store can hold two linked children. Mission progress and per-child saved programs are stored in onboard flash. |
| `esp32s3_sim_profiles` | Playing and testing missions before real profiles are provisioned | The normal robot runtime, including motors and the remote, with one simulated child already active. You can start Adventure 1 missions without enrolling a child or inserting a profile card. | The simulated child’s mission stars and unlocks reset on reboot. Ordinary Blocks storage still uses onboard flash. |
| `esp32s3_sync_fixture` | Developing or testing app-side Bluetooth profile sync | A dedicated bench runtime that advertises as **ELXIE Sync Fixture**. It serves a two-page snapshot for fictional children Maya and Arun. The motors, physical remote, and Blocks Bluetooth service are disabled. | Fixture data lives in `/ffat/sync-fixture` and persists across reboots. The fixture uses its own directory alongside the normal profile store. |

The default environment is `esp32s3_dev`. The simulator inherits its board settings and substitutes an in-memory mission profile and progress store. The fixture inherits the same board settings and boots into a dedicated sync test application. One environment runs on the robot at a time. Uploading `esp32s3_dev` again returns the robot to normal operation. [PlatformIO configuration](../../firmware/robot/platformio.ini)

Live app enrollment and production profile sync are still pending. The fixture covers app-side snapshot reads and local acknowledgement with synthetic data. [Profile system report](PROFILE_SYSTEM_REPORT.md) · [Fixture contract](../../contracts/product/SYNC_FIXTURE.md)

## 2. Open the project and check PlatformIO

Start in the firmware repository root, the folder containing `firmware/` and `docs/`. PlatformIO reads the robot’s settings from `firmware/robot/platformio.ini`. The `.pio/build/` folder holds generated output. [PlatformIO command reference](https://docs.piolabs.com/reference/cli/pio-run)

```bash
pio --version
```

If your shell reports `pio: command not found`, open the PlatformIO Core CLI terminal in VS Code or, on Linux, try the installed executable directly. Use that path in place of `pio` in the commands below. If the executable is also missing, follow the PlatformIO installation guide. [Install PlatformIO Core](https://docs.piolabs.com/get-started/install)

```bash
"$HOME/.platformio/penv/bin/pio" --version
```

If your terminal is already inside `.pio/build/`, either return to the repository root or use an absolute project path after `-d`. For example, this builds the normal firmware on a checkout under `~/Documents/elxie/Elxie_Firmware`. Adjust the path for your checkout.

```bash
"$HOME/.platformio/penv/bin/pio" run -d "$HOME/Documents/elxie/Elxie_Firmware/firmware/robot" -e esp32s3_dev
```

## 3. Compile without a robot

`-d` selects the project directory and `-e` selects the environment. Run the command for the environment you want to compile. PlatformIO prints `[SUCCESS]` when compilation finishes and writes the application binary to `firmware/robot/.pio/build/<environment>/firmware.bin`. [PlatformIO command reference](https://docs.piolabs.com/reference/cli/pio-run)

```bash
pio run -d firmware/robot -e esp32s3_dev
pio run -d firmware/robot -e esp32s3_sim_profiles
pio run -d firmware/robot -e esp32s3_sync_fixture
```

## 4. Flash the robot over USB

Connect the robot with a USB **data** cable and close any serial monitor. Disconnect other development boards so PlatformIO can identify the robot more easily. Use an authorized lab robot for the fixture. Keep the wheels clear of the bench when booting either build that enables motion. [Firmware project instructions](../../AGENTS.md) · [Fixture bench procedure](../../contracts/product/SYNC_FIXTURE.md#bench-procedure)

Run **one** of the following commands. `-t upload` builds as needed and writes the firmware. PlatformIO tries to detect the serial port automatically. A successful upload usually resets the board into the selected firmware. [PlatformIO command reference](https://docs.piolabs.com/reference/cli/pio-run)

```bash
# Normal robot firmware. Use this again to switch back from a test build.
pio run -d firmware/robot -e esp32s3_dev -t upload

# Normal robot runtime with a simulated child.
pio run -d firmware/robot -e esp32s3_sim_profiles -t upload

# Cardless Bluetooth sync fixture.
pio run -d firmware/robot -e esp32s3_sync_fixture -t upload
```

All three builds use the same partition layout. A standard firmware upload preserves the FFat data partition on that layout. A full chip erase can delete saved profiles and programs. Switching builds uses the upload commands above.

### Find the serial port manually

Run `pio device list` with the robot unplugged, then again after plugging it in. Look for the newly listed device, such as `/dev/ttyUSB0` or `/dev/ttyACM0` on Linux, `/dev/cu.usbserial-*` on macOS, or `COM5` on Windows. Add `--upload-port` with the actual value to the command for your chosen build. [PlatformIO command reference](https://docs.piolabs.com/reference/cli/pio-run)

```bash
pio device list
pio run -d firmware/robot -e esp32s3_sync_fixture -t upload --upload-port /dev/ttyUSB0
```

## 5. Check what booted

Open a USB serial monitor at **115200 baud**. Replace the example port if needed. If you want to see the startup log, tap the robot’s reset button while the monitor is open. Press `Ctrl+C` to close the monitor before the next upload. [PlatformIO serial monitor reference](https://docs.piolabs.com/reference/cli/pio-device/monitor)

```bash
pio device monitor --port /dev/ttyUSB0 --baud 115200 --echo
```

- **Normal firmware.** Look for the normal startup log and the home screen. Use the paired remote to open the menu. To play a profile-backed Adventure mission, use a robot with an active, already-provisioned child. [Normal startup code](../../firmware/robot/src/main.cpp#L191) · [Mission integration](MISSION_ENGINE.md#profile-storage-integration)
- **Simulated profiles.** Look for `[MISSIONS] Simulated child, RAM-only progress` in the boot log. Start an Adventure 1 mission from the robot menu. Rebooting resets the simulated mission progress. [Simulator startup code](../../firmware/robot/src/main.cpp#L221)
- **Sync fixture.** Scan for **ELXIE Sync Fixture** in the app. `device.hello` includes `sync.fixture.v1` when storage is ready. In the serial monitor, type `fixture-status` and press Enter. A freshly seeded fixture reports `maya=1 arun=3`. To test a change, send `fixture-maya-2`, then send `fixture-status` again to confirm the commit. That change persists across reboot. `fixture-revoke` ends the current transfer and the app must send a fresh `device.hello`. [Fixture bench procedure](../../contracts/product/SYNC_FIXTURE.md#bench-procedure)

## Troubleshooting

| Symptom | What to check |
|---|---|
| `pio: command not found` | Open the PlatformIO Core CLI terminal in VS Code or use the full executable path from step 2. |
| PlatformIO cannot find `platformio.ini` | Run from the repo root with `-d firmware/robot` or pass the absolute path to the `firmware/robot` directory. |
| No port appears in `pio device list` | Try a known USB data cable and a different USB port. Check that the robot is powered. If it still fails, check whether your OS detects the board’s USB-to-serial adapter. |
| Permission denied opening the port | On Linux, check your account’s serial-port access and the [PlatformIO udev setup](https://docs.piolabs.com/get-started/install#linux-udev-rules). |
| Port is busy | Close the VS Code serial monitor and any other serial terminal, then retry. |
| Upload stalls at `Connecting...` | Confirm the port. If the ESP32-S3 board has `BOOT` and `EN` or `RESET` buttons, hold `BOOT`, tap `EN` or `RESET`, then release `BOOT` and retry. [Espressif bootloader instructions](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html#manual-bootloader) |
| A mission shows **Low battery** before starting or during play | Check the robot’s battery switch and charge. USB can power the menu while the robot reports a low battery. The firmware blocks a new mission or stops an active one in this state. With the pack switched on, type `battery?` in the serial monitor to check the robot and remote readings. [Battery checks](TESTBENCH_README.md#battery-readings) |
| A mission shows **Mission stopped** and returns to Games | Read the second line on the OLED for the cause. A lost remote connection, a change in control, head touch while driving, or an obstacle ahead can end the attempt. The serial log also shows the reason. |
| The fixture advertises but its sync capability is missing | Type `fixture-status` in the serial monitor. `FIXTURE storage unavailable` means the fixture did not open its store. Keep the existing flash contents and check the boot log. [Fixture storage behavior](../../contracts/product/SYNC_FIXTURE.md#bench-procedure) |

The integration log records successful compilation of all three environments and host coverage of mission saves. Physical acceptance of that integration is still pending. Garage’s scoring window can be blocked by the current obstacle stop, and Special Delivery still needs distance calibration on the robot. [Integration verification](dev_lop.md#adventure-1-integration) · [Mission hardware checks](MISSION_ENGINE.md#profile-storage-integration)

# HP ProDesk Fan Error Fix

Automatically dismisses the intermittent HP ProDesk 400 G6 BIOS **"900 - CPU Fan Not Detected"** error using a Raspberry Pi Pico acting as a USB HID keyboard.

---

## The Problem

The HP ProDesk 400 G6 Mini occasionally fails to detect the CPU fan RPM signal during POST, halting boot with:

```
900 - CPU Fan Not Detected
Press <Enter> to Continue
```

The fan works fine — it's a BIOS detection glitch. But on a headless Proxmox server, this means a stuck boot with no one around to press Enter.

---

## The Solution

A Raspberry Pi Pico (~£7) plugged into a rear USB port, running a sketch that:

1. Waits for POST to complete
2. Sends 10 Enter keypresses spaced over 50 seconds
3. Monitors for reboots and repeats automatically

**Design philosophy: "Dumb and Reliable" over "Smart and Fragile."**
The sketch sends Enter unconditionally. If the error appears, it's dismissed. If it doesn't, extra Enter keypresses during GRUB/boot are harmless.

### Timing

| Boot type | Wait | Total time |
|-----------|------|------------|
| Cold boot | 45s fixed delay | ~95s |
| Warm reboot (Proxmox) | 5s (after USB disconnect detection) | ~55s |

Warm reboots are 40 seconds faster because the sketch detects the USB disconnect that occurs when the BIOS reinitializes the USB controller (~1 second before the POST beep), resets the Pico, and uses a much shorter wait.

---

## Hardware Requirements

- Raspberry Pi Pico (any variant — Pico, Pico W, Pico 2, Pico 2 W; tested on Pico 2 W only)
- Micro-USB to USB-A cable
- Any available rear USB port on the HP ProDesk 400 G6 Mini

No external power needed — the Pico draws power from the USB port.

---

## Software Requirements

**[Arduino IDE](https://www.arduino.cc/en/software)** (free download for Windows, macOS, Linux)

Once installed, add the Pico board package:

1. Open Arduino IDE → Preferences
2. Paste the following into **Additional Boards Manager URLs**:
   ```
   https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
   ```
3. Go to Tools → Board → Boards Manager, search for **"Pico"**, and install **Raspberry Pi Pico/RP2040/RP2350 by Earle F. Philhower, III** (v5.5.0+)

Then set:
- **Tools → Board:** Raspberry Pi Pico 2 (or whichever variant you're using)
- **Tools → USB Stack: Adafruit TinyUSB** — this is critical; the standard "Pico SDK" stack is ignored by the BIOS

No additional libraries needed — TinyUSB is included with the board package.

---

## Installation

**1. Get the code**

Clone this repo or download it as a ZIP, then open `prodesk_boot_workaround/prodesk_boot_workaround.ino` in Arduino IDE. (Arduino requires the sketch file to live inside a folder of the same name — this repo is already structured correctly.)

**2. Configure Arduino IDE**

Follow the steps in [Software Requirements](#software-requirements) above to install the board package and set the correct board and USB stack.

**3. Upload (first time — BOOTSEL mode)**
1. Hold the BOOTSEL button on the Pico
2. Plug it into your computer via USB — a mass storage drive will appear (`RPI-RP2` on Pico/Pico W, `RP2350` on Pico 2/Pico 2 W)
3. In Arduino IDE: Tools → Port → "UF2 Board"
4. Click Upload

**4. Subsequent uploads**

Arduino auto-detects the port. Just click Upload.

---

## LED Patterns

| Pattern | Meaning |
|---------|---------|
| Solid ON (~45s cold / ~5s warm) | Waiting for POST to complete |
| 1 blink | Init complete |
| 2 blinks | Keyboard ready |
| 3 blinks | Starting to send Enter |
| Blink per keypress (10x, 5s apart) | Sending Enter keys |
| Slow blink (2s on/off) | Idle — monitoring for next reboot |
| 5 fast blinks | Reboot detected — resetting Pico |

**Troubleshooting:**
- **No LED:** Pico not getting power — check USB connection
- **Solid ON, no blinks:** Code not running — re-upload sketch
- **LED blinks but BIOS ignores keypresses:** Wrong USB stack — set Tools → USB Stack → "Adafruit TinyUSB" and re-upload
- **No 5 fast blinks on reboot:** Old code or reboot detection not working — re-upload

---

## How It Works

### Cold Boot
The Pico powers on with the ProDesk, enumerates as a USB HID keyboard (~5-10s), then waits a fixed 45 seconds for POST to finish. It sends 10 Enter keypresses at 5-second intervals. If the fan error appears, one of these keypresses dismisses it. It then enters idle mode, slow-blinking the LED and watching for a USB disconnect.

### Warm Reboot
When Proxmox reboots, the BIOS reinitializes the USB controller ~34 seconds into the sequence — approximately 1 second before the POST beep. The Pico detects this USB disconnect, blinks 5 times, writes a "warm reboot" flag to the watchdog scratch register (a hardware register that survives reset), gracefully disconnects from USB, and triggers a watchdog reset.

On the next startup, `setup()` reads the scratch register and uses a 5-second wait instead of 45 — the beep has just happened or is about to happen by the time re-enumeration completes.

### Why Adafruit TinyUSB?
The HP ProDesk BIOS sends a `SET_PROTOCOL(0)` USB control request to switch the keyboard into Boot Protocol mode. The standard `Keyboard.h` / Pico SDK stack doesn't implement the required `tud_hid_set_protocol_cb()` callback, so the BIOS ignores all keypresses. Adafruit TinyUSB handles this correctly.

---

## Full Documentation

See [`docs/NOTES.md`](docs/NOTES.md) for complete technical details including:
- Timing analysis tables
- Key technical discoveries and failed approaches
- Edge cases and race conditions
- Alternative solutions considered
- Lessons learned

---

## License

MIT — see [LICENSE](LICENSE)

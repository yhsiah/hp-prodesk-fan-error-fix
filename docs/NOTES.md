# HP ProDesk Fan Error Automation — Technical Notes

**Status:** Working | **Last Updated:** February 19, 2026

---

## Problem

HP ProDesk 400 G6 Mini (Proxmox host) intermittently halts at POST (Power-On Self-Test — the hardware checks BIOS runs before loading the OS) with:

```
900 - CPU Fan Not Detected
Press <Enter> to Continue
```

The fan works fine. The BIOS occasionally fails to read the RPM signal. On a headless server, this means a stuck boot with no one to press Enter.

---

## Solution

A Raspberry Pi Pico plugged into a rear USB port, presenting itself to the BIOS as a USB keyboard and sending Enter keypresses automatically after POST.

Any Pico variant (Pico, Pico W, Pico 2, Pico 2 W) should work — the sketch relies on USB hardware and the Adafruit TinyUSB library, which are consistent across the family. **Only the Pico 2 W has been tested and verified.**

**Design principle: unconditional operation.** The sketch sends Enter regardless of whether the error appeared. If the error is present, Enter dismisses it. If not, the extra keypresses are harmless — GRUB selects its default entry, boot messages get newlines, the login prompt shows blank lines. No negative consequences either way.

---

## How It Works

### Cold Boot
Pico powers on alongside the ProDesk, enumerates as a USB keyboard (~5-10s), then waits a fixed **45 seconds** for POST to finish. It sends 10 Enter keypresses at 5-second intervals, then enters idle mode (slow LED blink), watching for USB disconnect.

The 45s wait cannot be shortened — USB connects once at ~5-10s and stays connected throughout POST. There is no detectable event that signals the beep is imminent. Tested and confirmed.

### Warm Reboot
When Proxmox reboots, the BIOS reinitialises the USB controller ~34 seconds into the reboot sequence — approximately **1 second before the POST beep**. The Pico detects this USB disconnect, performs 5 fast blinks, then resets itself.

On the next startup, it checks a hardware flag (see [Warm Reboot Detection](#warm-reboot-detection)) and uses a **5-second wait** instead of 45s — by the time re-enumeration completes, the beep has just happened or is about to.

**Result:** ~55s warm reboot vs ~95s cold boot.

---

## Hardware Setup

- Raspberry Pi Pico (any variant — Pico, Pico W, Pico 2, Pico 2 W; tested on Pico 2 W)
- Micro-USB to USB-A cable (~£2)
- Rear USB 3.0 port on ProDesk (blue port preferred; front panel ports can be unreliable in BIOS)

No external power needed — Pico draws from the USB port.

**Total cost: ~£9** (vs £100-150+ for repair or motherboard replacement)

---

## Arduino Setup

**Board package:** Raspberry Pi Pico/RP2040/RP2350 by Earle F. Philhower, III (v5.5.0+)
- Board URL: `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
- **Board:** Raspberry Pi Pico 2
- **USB Stack: Adafruit TinyUSB** — see [why this matters](#why-adafruit-tinyusb)

No additional library installs — TinyUSB is bundled with the board package.

---

## Upload

**First time (BOOTSEL mode):**
1. Hold BOOTSEL button on Pico, plug into computer
2. A mass storage drive appears (`RPI-RP2` on Pico/Pico W, `RP2350` on Pico 2/Pico 2 W)
3. Arduino IDE → Tools → Port → "UF2 Board" → Upload

**Subsequently:** Arduino auto-detects the port. Just click Upload.

---

## LED Patterns

| Pattern | Meaning |
|---------|---------|
| Solid ON (~45s cold / ~5s warm) | Waiting for POST |
| 1 blink | Init complete |
| 2 blinks | Keyboard ready |
| 3 blinks | Starting keypresses |
| Blink per keypress (10×, 5s apart) | Sending Enter |
| Slow blink (2s on/off) | Idle — monitoring for reboot |
| 5 fast blinks | USB disconnect detected — resetting |

**Quick diagnosis:**
- No LED → no power, check USB
- Solid ON, no blinks → code not running, re-upload
- Blinks happen but BIOS ignores keypresses → wrong USB stack (see below)
- No 5 fast blinks on reboot → re-upload latest code

---

## Key Technical Decisions

### Why Adafruit TinyUSB?

During early boot, the BIOS operates in a simplified mode and sends a USB control request called `SET_PROTOCOL(0)` to switch the keyboard into **Boot Protocol** (a minimal keyboard format defined in the USB HID spec, Appendix B — used before a full OS and its drivers are loaded). The keyboard must respond correctly to this handshake or the BIOS ignores it entirely.

Tested and failed:
- **CircuitPython** (`boot_device=1`) — system froze on the error screen
- **Arduino + standard `Keyboard.h` / Pico SDK USB stack** — BIOS accepted the device but ignored all keypresses

Only **Adafruit TinyUSB** properly implements the `tud_hid_set_protocol_cb()` callback that handles this handshake. It's included in the arduino-pico board package; no separate install needed.

---

### Why Graceful USB Disconnect Before Reset?

Naive approach: trigger a watchdog reset (a hardware timer that forces a microcontroller restart if not periodically "kicked" — here used deliberately to reboot the Pico) directly when a reboot is detected.

**Problem:** A hard watchdog reset kills USB mid-conversation. The host PC (the ProDesk's BIOS) sees the device vanish without a proper disconnect, gets confused about its state, and fails to enumerate the Pico correctly on reconnect — leaving it permanently offline.

**Solution:** Call `TinyUSBDevice.detach()` first. This sends a proper USB disconnect signal, giving the host time to process it cleanly. Then the watchdog reset fires. The host treats the reconnection as a fresh device and enumeration succeeds.

`reset_usb_boot()` was considered but rejected — despite the name, it always boots into BOOTSEL (firmware-flash) mode, not back into the program. There's no parameter to change this; it's by design.

---

### Warm Reboot Detection

**Problem:** After a watchdog reset, RAM is wiped — so any flag stored in a variable is gone.

**Solution:** The Pico's watchdog peripheral includes a set of **scratch registers** — small hardware registers that survive a watchdog reset. Before resetting, the code writes a magic value (`0xB007C0DE`) to `watchdog_hw->scratch[0]`. On the next `setup()`, if that value is still there, it's a warm reboot. The flag is cleared immediately to prevent false positives.

Other options considered:
| Method | Problem |
|--------|---------|
| RAM variable | Wiped on reset |
| EEPROM | Slow, unnecessary flash wear |
| File system | Pico has none by default |
| Scratch register | Survives watchdog reset — perfect fit |

---

## Troubleshooting

### BIOS ignores keypresses
Almost always the USB stack. Verify: Tools → USB Stack → **Adafruit TinyUSB**, then re-upload.

### Code won't compile

| Error | Fix |
|-------|-----|
| `'Adafruit_TinyUSB.h' file not found` | Set USB Stack to "Adafruit TinyUSB" in Tools |
| `'TinyUSBDevice' was not declared` | Confirm board = "Raspberry Pi Pico 2" + USB Stack = "Adafruit TinyUSB" |
| `'watchdog_enable' was not declared` | Add `#include <hardware/watchdog.h>` |
| `'watchdog_hw' was not declared` | Add `#include <hardware/structs/watchdog.h>` |

### Warm reboot not working
- No 5 fast blinks → re-upload latest code, confirm `watchdog_enable(1, 1)` is present
- Pico shows as a mass storage drive (`RPI-RP2` or `RP2350`) → accidentally reset into BOOTSEL mode, re-upload
- LED goes off and stays off → enumeration failed, check graceful disconnect logic

### Timing adjustments
- Cold boot misses error: increase `delay(45000)` → `delay(50000)`
- Warm reboot too slow: decrease `delay(5000)` → `delay(3000)`

---

## Edge Cases

**Reboot during keypress sequence:** Pico continues sending keypresses until USB disconnects at ~34s (BIOS reinitialising). Disconnect is detected in `loop()`, Pico resets as a warm reboot. Self-healing.

**Power loss:** Both Pico and ProDesk lose power simultaneously. Scratch register is not set, so next boot uses 45s cold boot timing. Graceful degradation.

**Rapid consecutive reboots:** Each reboot triggers the disconnect detection independently. Each gets the optimised 5s warm timing.

---

## Alternatives Considered

| Option | Why rejected |
|--------|-------------|
| Bridge fan connector pins to simulate RPM signal | Requires soldering, voids warranty |
| Disable fan check in BIOS | No such setting exists on this model |
| Motherboard replacement | ~£120+, not worth it for a rare intermittent fault |
| Teensy microcontroller | Works but costs ~£10-16 vs £7, less readily available |
| Microphone + beep detection | Additional hardware, noise sensitivity, over-engineered |

---

## References

- [USB HID Specification](https://www.usb.org/sites/default/files/documents/hid1_11.pdf) — Boot Protocol defined in Appendix B
- [Adafruit TinyUSB Arduino](https://github.com/adafruit/Adafruit_TinyUSB_Arduino)
- [arduino-pico](https://github.com/earlephilhower/arduino-pico) — board package; [issue #1710](https://github.com/earlephilhower/arduino-pico/issues/1710) for Boot Protocol context
- [pikvm/pikvm #1441](https://github.com/pikvm/pikvm/issues/1441) — HP BIOS USB compatibility issues
- [Raspberry Pi Pico C SDK](https://www.raspberrypi.com/documentation/microcontrollers/c_sdk.html) — watchdog and scratch registers
- [Arduino Forum: Pi Pico MBED OS — USB device not always recognised](https://forum.arduino.cc/t/pi-pico-mbed-os-usb-device-not-always-recognised/962960) — watchdog reset USB enumeration failure


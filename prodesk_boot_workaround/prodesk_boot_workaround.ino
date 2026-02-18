#include "Adafruit_TinyUSB.h"
#include <hardware/watchdog.h>
#include <hardware/structs/watchdog.h>

#define WARM_REBOOT_MAGIC 0xB007C0DE

const int LED_PIN = LED_BUILTIN;

uint8_t const desc_hid_report[] = {
  TUD_HID_REPORT_DESC_KEYBOARD()
};

Adafruit_USBD_HID usb_hid;

void fastBlink(int count, int delayMs) {
  for (int i = 0; i < count; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(delayMs);
    digitalWrite(LED_PIN, LOW);
    delay(delayMs);
  }
}

void setup() {
  if (!TinyUSBDevice.isInitialized()) {
    TinyUSBDevice.begin(0);
  }

  usb_hid.setBootProtocol(HID_ITF_PROTOCOL_KEYBOARD);
  usb_hid.setPollInterval(2);
  usb_hid.setReportDescriptor(desc_hid_report, sizeof(desc_hid_report));
  usb_hid.setStringDescriptor("TinyUSB Boot Keyboard");
  usb_hid.begin();

  if (TinyUSBDevice.mounted()) {
    TinyUSBDevice.detach();
    delay(10);
    TinyUSBDevice.attach();
  }

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  // Wait for initial USB enumeration
  while (!TinyUSBDevice.mounted()) {
    delay(1);
  }

  // Check if this was a warm reboot
  bool isWarmReboot = (watchdog_hw->scratch[0] == WARM_REBOOT_MAGIC);
  watchdog_hw->scratch[0] = 0;  // Clear flag

  // Adaptive timing based on boot type
  if (isWarmReboot) {
    // Warm reboot: USB disconnect happened ~1s before beep
    // By the time we re-enumerate, beep just happened or about to happen
    delay(5000);
  } else {
    // Cold boot: No USB disconnect signal available
    // Must use fixed delay for POST completion
    delay(45000);
  }

  // Send keypress sequence
  blinkLED(1, 300);

  delay(1000);
  blinkLED(2, 200);

  delay(2000);
  blinkLED(3, 200);

  for (int i = 0; i < 10; i++) {
    uint8_t keycode[6] = {0};
    keycode[0] = HID_KEY_ENTER;
    usb_hid.keyboardReport(0, 0, keycode);

    digitalWrite(LED_PIN, LOW);
    delay(100);

    usb_hid.keyboardRelease(0);

    digitalWrite(LED_PIN, HIGH);
    delay(4900);
  }

  digitalWrite(LED_PIN, LOW);
}

void loop() {
  #ifdef TINYUSB_NEED_POLLING_TASK
  TinyUSBDevice.task();
  #endif

  static bool wasConnected = false;
  static unsigned long lastCheck = 0;
  static unsigned long lastBlink = 0;
  static bool ledState = false;
  
  // Check USB state every 100ms
  if (millis() - lastCheck > 100) {
    lastCheck = millis();
    
    bool isConnected = TinyUSBDevice.mounted();
    
    if (wasConnected && !isConnected) {
      // Reboot detected: 5 fast blinks
      fastBlink(5, 100);
      
      // Mark as warm reboot for next boot cycle
      watchdog_hw->scratch[0] = WARM_REBOOT_MAGIC;
      
      // Disconnect gracefully then reset
      TinyUSBDevice.detach();
      delay(250);
      watchdog_enable(1, 1);
      while(1);
    }
    
    wasConnected = isConnected;
  }

  // Slow idle blink (2 seconds on/off)
  if (millis() - lastBlink > 2000) {
    lastBlink = millis();
    ledState = !ledState;
    digitalWrite(LED_PIN, ledState ? HIGH : LOW);
  }
}

void blinkLED(int times, int delayMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(LED_PIN, LOW);
    delay(delayMs);
    digitalWrite(LED_PIN, HIGH);
    delay(delayMs);
  }
}
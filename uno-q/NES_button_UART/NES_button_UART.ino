#include <Arduino.h>
#include <Arduino_RouterBridge.h>

// UNO Q D0/D1 are USART1. RouterBridge uses its own internal LPUART,
// so Serial1 can be used as the controller link to the ESP32.
static HardwareSerial &esp32Serial = Serial1;
static const uint32_t ESP32_BAUD = 115200;

enum NesButton {
  BTN_UP = 0,
  BTN_DOWN,
  BTN_LEFT,
  BTN_RIGHT,
  BTN_A,
  BTN_B,
  BTN_START,
  BTN_SELECT
};

volatile uint16_t nesButtons = 0;

static void sendButtonState() {
  const uint8_t low = (uint8_t)(nesButtons & 0xFF);
  const uint8_t high = (uint8_t)(nesButtons >> 8);
  const uint8_t packet[] = {
    0xA5,
    0x5A,
    low,
    high,
    (uint8_t)(0xA5 ^ 0x5A ^ low ^ high)
  };

  esp32Serial.write(packet, sizeof(packet));
}

void set_input(int dx, int dy) {
  uint16_t next = nesButtons;
  next &= (uint16_t)~((1u << BTN_UP) | (1u << BTN_DOWN) |
                      (1u << BTN_LEFT) | (1u << BTN_RIGHT));

  if (dx < 0) next |= (uint16_t)1 << BTN_LEFT;
  if (dx > 0) next |= (uint16_t)1 << BTN_RIGHT;
  if (dy < 0) next |= (uint16_t)1 << BTN_UP;
  if (dy > 0) next |= (uint16_t)1 << BTN_DOWN;

  nesButtons = next;
}

void set_button(int button, int pressed) {
  if (button < 0 || button > 7) return;

  const uint16_t mask = (uint16_t)1 << button;
  if (pressed) nesButtons |= mask;
  else nesButtons &= (uint16_t)~mask;
}

void setup() {
  Bridge.begin();
  esp32Serial.begin(ESP32_BAUD);

  Bridge.provide_safe("set_input", set_input);
  Bridge.provide_safe("set_button", set_button);

  delay(100);
  sendButtonState();
  Serial.println("UNO Q UART controller ready; ESP32 link is D1/TX");
}

void loop() {
  // Periodic full-state packets ensure a dropped release event cannot leave
  // a button stuck on the ESP32.
  static unsigned long lastSend = 0;
  if (millis() - lastSend >= 20) {
    lastSend = millis();
    sendButtonState();
  }

  delay(1);
}

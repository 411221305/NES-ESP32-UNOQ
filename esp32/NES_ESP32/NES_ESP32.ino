#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <SPI.h>

extern "C" {
#include <nofrendo.h>
}

#define TFT_SCK   18
#define TFT_MOSI  23
#define TFT_CS    27
#define TFT_DC    21
#define TFT_RST   22
#define BUZZER_PIN 25
#define BUZZER_PIN_2 26

Arduino_DataBus *bus = new Arduino_ESP32SPI(
  TFT_DC,
  TFT_CS,
  TFT_SCK,
  TFT_MOSI,
  GFX_NOT_DEFINED,
  VSPI
);

Arduino_ILI9225 *gfx = new Arduino_ILI9225(bus, TFT_RST);
HardwareSerial controllerSerial(2);
static const int CONTROLLER_RX_PIN = 16;
static const int CONTROLLER_TX_PIN = 17;

extern bool esp32PrepareRom();
extern volatile uint16_t nesButtons;

static void readControllerPackets() {
  static uint8_t state = 0;
  static uint8_t low = 0;
  static uint8_t high = 0;
  static uint16_t lastReportedButtons = 0xFFFF;

  while (controllerSerial.available() > 0) {
    const uint8_t value = (uint8_t)controllerSerial.read();

    switch (state) {
      case 0:
        if (value == 0xA5) state = 1;
        break;
      case 1:
        if (value == 0x5A) state = 2;
        else state = (value == 0xA5) ? 1 : 0;
        break;
      case 2:
        low = value;
        state = 3;
        break;
      case 3:
        high = value;
        state = 4;
        break;
      default:
        if (value == (uint8_t)(0xA5 ^ 0x5A ^ low ^ high)) {
          nesButtons = (uint16_t)low | ((uint16_t)high << 8);
        }
        state = 0;
        break;
    }
  }

  if (nesButtons != lastReportedButtons) {
    lastReportedButtons = nesButtons;
    Serial.printf("Controller UART: mask=0x%04X\n", nesButtons);
  }
}

static void nofrendoTask(void *parameter) {
  (void)parameter;
  char *nofrendoArgs[1];
  nofrendoArgs[0] = (char *)"/fs/Chase.nes";
  Serial.println("Starting Nofrendo Chase test ROM on NodeMCU-32S...");
  nofrendo_main(1, nofrendoArgs);
  vTaskDelete(NULL);
}

void setup() {
  Serial.begin(115200);
  delay(500);

  controllerSerial.begin(115200, SERIAL_8N1,
                        CONTROLLER_RX_PIN, CONTROLLER_TX_PIN);
  Serial.println("Controller UART ready: RX GPIO16, TX GPIO17");

  gfx->begin(16000000);
  gfx->fillScreen(0x0000);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(BUZZER_PIN_2, OUTPUT);
  ledcAttachChannel(BUZZER_PIN, 880, 8, 6);
  ledcAttachChannel(BUZZER_PIN_2, 660, 8, 7);
  ledcWriteTone(BUZZER_PIN, 880);
  ledcWriteTone(BUZZER_PIN_2, 660);
  delay(180);
  ledcWriteTone(BUZZER_PIN, 0);
  ledcWriteTone(BUZZER_PIN_2, 0);
  delay(40);

  if (!esp32PrepareRom()) {
    gfx->setCursor(4, 4);
    gfx->setTextColor(0xF800);
    gfx->setTextSize(1);
    gfx->println("SPIFFS error");
    Serial.println("SPIFFS error");
    return;
  }

  Serial.printf("Free heap: %u, largest block: %u\n",
                ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  // Nofrendo needs one large framebuffer allocation.  Start it before the
  // Wi-Fi AP so the controller does not fragment the heap first.
  xTaskCreatePinnedToCore(nofrendoTask, "nofrendo", 8192, NULL, 1, NULL, 0);

}

void loop() {
  readControllerPackets();
  delay(1);
}

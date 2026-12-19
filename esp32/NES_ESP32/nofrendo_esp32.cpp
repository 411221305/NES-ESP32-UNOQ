#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <FS.h>
#include <SPIFFS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/timers.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

extern "C" {
#include <bitmap.h>
#include <event.h>
#include <nes/nes.h>
#include <nes/nesinput.h>
#include <nofconfig.h>
#include <nofrendo.h>
#include <osd.h>
#include <sndhrdw/nes_apu.h>
#include <vid_drv.h>
#include <log.h>
}

extern Arduino_ILI9225 *gfx;
extern const uint8_t chaseRom[];
extern const size_t chaseRomSize;
volatile bool nofrendoFirstFrameReady = false;
volatile uint16_t nesButtons = 0;

// The two passive buzzers reproduce Nofrendo's two pulse channels.
// The triangle, noise, and DMC channels remain emulated but are not sent to
// the two simple GPIO-driven buzzers.
static const int AUDIO_BUZZER_PIN_0 = 25;
static const int AUDIO_BUZZER_PIN_1 = 26;
static const int AUDIO_SAMPLE_RATE = 11025;
static const int AUDIO_SAMPLES_PER_FRAME = AUDIO_SAMPLE_RATE / 60;
static int16_t audioFrame[AUDIO_SAMPLES_PER_FRAME];
static void (*nesSoundCallback)(void *buffer, int size) = NULL;
static int lastBuzzerHz[2] = {0, 0};

bool esp32PrepareRom() {
  if (!SPIFFS.begin(true, "/fs")) {
    return false;
  }

  const char *romPath = "/Chase.nes";
  bool romIsReady = false;
  File existingRom = SPIFFS.open(romPath, FILE_READ);
  if (existingRom) {
    uint8_t header[16] = {0};
    const size_t size = existingRom.size();
    const size_t readCount = existingRom.read(header, sizeof(header));
    romIsReady = size == chaseRomSize &&
                 readCount == sizeof(header) &&
                 header[0] == 'N' && header[1] == 'E' &&
                 header[2] == 'S' && header[3] == 0x1A &&
                 header[7] == 0 && header[8] == 0 &&
                 header[9] == 0 && header[10] == 0 &&
                 header[11] == 0 && header[12] == 0 &&
                 header[13] == 0 && header[14] == 0 &&
                 header[15] == 0;
    existingRom.close();
  }

  if (!romIsReady) {
    SPIFFS.remove(romPath);
    File romFile = SPIFFS.open(romPath, FILE_WRITE);
    if (!romFile) {
      return false;
    }

    const size_t written = romFile.write(chaseRom, chaseRomSize);
    romFile.close();
    if (written != chaseRomSize) {
      return false;
    }
  }

  return true;
}

static uint8_t driverPlaceholderPixel = 0;
static uint16_t nesPalette[256];
static const int displayBlockRows = 8;
static uint16_t displayBlock[displayBlockRows * 176];
static bitmap_t *writeBitmap = NULL;
static uint32_t displayedFrames = 0;
static bool filesystemReleased = false;

static TimerHandle_t nesTimer = NULL;
static void (*nesTimerCallback)(void) = NULL;

static void nesTimerThunk(TimerHandle_t timer) {
  (void)timer;
  if (nesTimerCallback != NULL) {
    nesTimerCallback();
  }
}

static int serialLog(const char *text) {
  Serial.print(text);
  return 0;
}

static void displayWriteFrame(const uint8_t *lines[]) {
  displayedFrames++;
  if (displayedFrames <= 3 || (displayedFrames % 60) == 0) {
    Serial.print("Nofrendo frame ");
    Serial.print(displayedFrames);
    Serial.print(" first=");
    Serial.println(lines[0][0]);
  }

  gfx->startWrite();
  gfx->writeAddrWindow(0, 27, 176, 165);

  for (int blockY = 0; blockY < 165; blockY += displayBlockRows) {
    const int rows = (165 - blockY < displayBlockRows)
                         ? (165 - blockY)
                         : displayBlockRows;

    for (int row = 0; row < rows; row++) {
      const int y = blockY + row;
      const uint8_t *source = lines[(y * 240) / 165];
      for (int x = 0; x < 176; x++) {
        displayBlock[row * 176 + x] =
            nesPalette[source[(x * 256) / 176]];
      }
    }

    gfx->writePixels(displayBlock, rows * 176);
  }

  gfx->endWrite();

  // The ROM and configuration have already been read by the first frame.
  // Unmounting SPIFFS releases its bookkeeping memory for the Wi-Fi stack.
  if (!filesystemReleased) {
    SPIFFS.end();
    filesystemReleased = true;
    Serial.printf("Released SPIFFS for Wi-Fi: free heap %u, largest block %u\n",
                  ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  }

  nofrendoFirstFrameReady = true;
  vTaskDelay(1);
}

static int videoInit(int width, int height) {
  (void)width;
  (void)height;
  return 0;
}

static void videoShutdown() {
}

static int videoSetMode(int width, int height) {
  (void)width;
  (void)height;
  return 0;
}

static void videoSetPalette(rgb_t *palette) {
  for (int i = 0; i < 256; i++) {
    nesPalette[i] = ((palette[i].r >> 3) << 11) |
                    ((palette[i].g >> 2) << 5) |
                    (palette[i].b >> 3);
  }
}

static void videoClear(uint8 color) {
  (void)color;
  gfx->fillScreen(0x0000);
}

static bitmap_t *videoLockWrite() {
  writeBitmap = bmp_createhw(&driverPlaceholderPixel, 256, 240, 256);
  return writeBitmap;
}

static void videoFreeWrite(int numDirties, rect_t *dirtyRects) {
  (void)numDirties;
  (void)dirtyRects;
  bmp_destroy(&writeBitmap);
}

static int pulseFrequencyHz(const rectangle_t *channel) {
  if (channel == NULL || !channel->enabled || channel->vbl_length <= 0 ||
      channel->freq < 8) {
    return 0;
  }

  // A channel can remain enabled while its envelope has already faded out.
  // Ignore the tiny residual output so the last note does not hang forever.
  const int envelope = channel->fixed_envelope
                           ? channel->volume
                           : (channel->env_vol ^ 0x0F);
  if (envelope == 0 || abs(channel->output_vol) < 256) {
    return 0;
  }

  // NES pulse frequency = CPU clock / (16 * (period + 1)).
  int frequency = 1789773 / (16 * (channel->freq + 1));
  return constrain(frequency, 80, 2200);
}

static void updateBuzzer(int pin, int slot, int targetHz) {
  if (targetHz <= 0) {
    if (lastBuzzerHz[slot] != 0) {
      ledcWriteTone(pin, 0);
      lastBuzzerHz[slot] = 0;
    }
    return;
  }

  if (lastBuzzerHz[slot] == 0 ||
      abs(targetHz - lastBuzzerHz[slot]) >= 8) {
    ledcWriteTone(pin, targetHz);
    lastBuzzerHz[slot] = targetHz;
  }
}

static void videoBlit(bitmap_t *bitmap, int numDirties, rect_t *dirtyRects) {
  (void)numDirties;
  (void)dirtyRects;

  if (nesSoundCallback != NULL) {
    nesSoundCallback(audioFrame, AUDIO_SAMPLES_PER_FRAME);

    apu_t apu;
    apu_getcontext(&apu);
    updateBuzzer(AUDIO_BUZZER_PIN_0, 0, pulseFrequencyHz(&apu.rectangle[0]));
    updateBuzzer(AUDIO_BUZZER_PIN_1, 1, pulseFrequencyHz(&apu.rectangle[1]));
  } else {
    updateBuzzer(AUDIO_BUZZER_PIN_0, 0, 0);
    updateBuzzer(AUDIO_BUZZER_PIN_1, 1, 0);
  }

  displayWriteFrame((const uint8_t **)bitmap->line);
}

static viddriver_t nesVideoDriver = {
  "MAR2201 ILI9225",
  videoInit,
  videoShutdown,
  videoSetMode,
  videoSetPalette,
  videoClear,
  videoLockWrite,
  videoFreeWrite,
  videoBlit,
  false
};

extern "C" void *mem_alloc(int size, bool preferFastMemory) {
  (void)preferFastMemory;
  return calloc(1, (size_t)size);
}

extern "C" void osd_setsound(void (*playfunc)(void *buffer, int size)) {
  nesSoundCallback = playfunc;
}

extern "C" void osd_getsoundinfo(sndinfo_t *info) {
  info->sample_rate = AUDIO_SAMPLE_RATE;
  info->bps = 16;
}

extern "C" int osd_init(void) {
  nofrendo_log_chain_logfunc(serialLog);
  ledcWriteTone(AUDIO_BUZZER_PIN_0, 0);
  ledcWriteTone(AUDIO_BUZZER_PIN_1, 0);
  lastBuzzerHz[0] = 0;
  lastBuzzerHz[1] = 0;
  gfx->fillScreen(0x0000);
  return 0;
}

extern "C" void osd_shutdown(void) {
  ledcWriteTone(AUDIO_BUZZER_PIN_0, 0);
  ledcWriteTone(AUDIO_BUZZER_PIN_1, 0);
  lastBuzzerHz[0] = 0;
  lastBuzzerHz[1] = 0;
  if (nesTimer != NULL) {
    xTimerStop(nesTimer, 0);
    xTimerDelete(nesTimer, 0);
    nesTimer = NULL;
  }
}

extern "C" void osd_getvideoinfo(vidinfo_t *info) {
  info->default_width = 256;
  info->default_height = 240;
  info->driver = &nesVideoDriver;
}

extern "C" void osd_getinput(void) {
  static uint16_t previousButtons = 0;
  const uint16_t buttons = nesButtons;
  const uint16_t changed = buttons ^ previousButtons;

  const int eventCodes[8] = {
    event_joypad1_up,
    event_joypad1_down,
    event_joypad1_left,
    event_joypad1_right,
    event_joypad1_a,
    event_joypad1_b,
    event_joypad1_start,
    event_joypad1_select
  };

  for (int i = 0; i < 8; i++) {
    const uint16_t mask = (uint16_t)1 << i;
    if (changed & mask) {
      event_t handler = event_get(eventCodes[i]);
      if (handler != NULL) {
        handler((buttons & mask) ? INP_STATE_MAKE : INP_STATE_BREAK);
      }
    }
  }

  previousButtons = buttons;
}

extern "C" void osd_getmouse(int *x, int *y, int *button) {
  if (x != NULL) *x = 0;
  if (y != NULL) *y = 0;
  if (button != NULL) *button = 0;
}

extern "C" int osd_installtimer(int frequency, void *func, int funcsize,
                                  void *counter, int countersize) {
  (void)funcsize;
  (void)counter;
  (void)countersize;

  if (frequency <= 0 || func == NULL) {
    return -1;
  }

  nesTimerCallback = (void (*)(void))func;
  const TickType_t period = pdMS_TO_TICKS((1000 + frequency - 1) / frequency);
  nesTimer = xTimerCreate("nes", period < 1 ? 1 : period, pdTRUE, NULL,
                          nesTimerThunk);
  if (nesTimer == NULL || xTimerStart(nesTimer, 0) != pdPASS) {
    return -1;
  }

  return 0;
}

extern "C" void osd_fullname(char *fullname, const char *shortname) {
  if (fullname == NULL) return;
  if (shortname == NULL) {
    fullname[0] = ' ';
    return;
  }

  strncpy(fullname, shortname, PATH_MAX - 1);
  fullname[PATH_MAX - 1] = ' ';
}

extern "C" char *osd_newextension(char *string, char *extension) {
  if (string == NULL || extension == NULL) return string;

  const size_t length = strlen(string);
  const size_t extensionLength = strlen(extension);
  if (length >= 3 && extensionLength >= 4) {
    string[length - 3] = extension[1];
    string[length - 2] = extension[2];
    string[length - 1] = extension[3];
  }

  return string;
}

extern "C" int osd_makesnapname(char *filename, int length) {
  (void)filename;
  (void)length;
  return -1;
}

extern "C" int osd_main(int argc, char *argv[]) {
  (void)argc;
  (void)argv;

  static char configFilename[] = "/fs/nofrendo.cfg";
  static char romFilename[] = "/fs/Chase.nes";

  config.filename = configFilename;
  return main_loop(romFilename, system_autodetect);
}

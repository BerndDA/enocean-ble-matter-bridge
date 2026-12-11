// Check whether an EnOcean TCM (e.g. the Raspberry Pi hat with a TCM 310)
// answers ESP3 at all. Wiring (hat header pin numbers):
//   ESP32 3V3 -> hat 1, GND -> hat 6, GPIO26 -> hat 8 (TCM RX), GPIO25 <- hat 10 (TCM TX)
// Every cycle: report idle levels of both data lines, then send CO_RD_IDBASE
// in normal and swapped orientation and dump whatever comes back.
#include <Arduino.h>

static const int PIN_A = 26; // normal: ESP TX -> hat pin 8
static const int PIN_B = 25; // normal: ESP RX <- hat pin 10
static const uint8_t RD_IDBASE[] = {0x55, 0x00, 0x01, 0x00, 0x05, 0x70, 0x08, 0x38};

static int level(int pin, int mode) {
  pinMode(pin, mode);
  delay(5);
  return digitalRead(pin);
}

static void idle_levels() {
  Serial2.end();
  for (int pin : {PIN_A, PIN_B}) {
    Serial.printf("  GPIO%d idle: pulldown=%d nopull=%d pullup=%d\n", pin,
                  level(pin, INPUT_PULLDOWN), level(pin, INPUT), level(pin, INPUT_PULLUP));
    pinMode(pin, INPUT);
  }
}

static void probe(const char *name, int rx, int tx) {
  Serial2.begin(57600, SERIAL_8N1, rx, tx);
  delay(20);
  while (Serial2.available()) Serial2.read();
  Serial2.write(RD_IDBASE, sizeof RD_IDBASE);
  Serial2.flush();
  uint8_t buf[64];
  size_t n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 300 && n < sizeof buf) {
    if (Serial2.available()) buf[n++] = Serial2.read();
  }
  Serial.printf("  %s (RX GPIO%d, TX GPIO%d): %u bytes", name, rx, tx, (unsigned)n);
  for (size_t i = 0; i < n; i++) Serial.printf(" %02X", buf[i]);
  Serial.println();
  // Response: 55 00 05 01 02 cs | 00 FF xx xx xx | changes | cs (13 bytes)
  for (size_t i = 0; i + 13 <= n; i++) {
    if (buf[i] == 0x55 && buf[i + 4] == 0x02 && buf[i + 6] == 0x00) {
      Serial.printf("  -> TCM answered, base ID %02X%02X%02X%02X\n", buf[i + 7], buf[i + 8],
                    buf[i + 9], buf[i + 10]);
      break;
    }
  }
  Serial2.end();
}

// Listen only: a TCM forwards every received radio telegram (ERP1, 55 00 07 07 01 ...)
// on its own, so pressing an EnOcean switch shows whether its TX works at all.
static void listen(int rx, uint32_t ms) {
  Serial2.begin(57600, SERIAL_8N1, rx, -1);
  uint32_t t0 = millis();
  size_t n = 0;
  Serial.printf("  listen GPIO%d %lu ms:", rx, (unsigned long)ms);
  while (millis() - t0 < ms) {
    if (Serial2.available()) {
      Serial.printf(" %02X", Serial2.read());
      n++;
    }
  }
  Serial.printf(" (%u bytes)\n", (unsigned)n);
  Serial2.end();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\ntcm-esp32: TCM ESP3 probe");
}

void loop() {
  static unsigned cycle;
  Serial.printf("cycle %u\n", ++cycle);
  idle_levels();
  probe("normal ", PIN_B, PIN_A);
  probe("swapped", PIN_A, PIN_B);
  listen(PIN_A, 4000);
  listen(PIN_B, 4000);
}

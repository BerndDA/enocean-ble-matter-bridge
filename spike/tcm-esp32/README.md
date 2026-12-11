# TCM check on an ESP32

Checks whether an EnOcean TCM (e.g. the Raspberry Pi hat with a TCM 310) answers at all, independent of the EnMT carrier. Runs on an ESP32 DevKitC V4 and prints over USB (115200 baud), every cycle:

- the idle level of both data lines with pull-down, no pull and pull-up (a line the TCM drives reads the same with every pull);
- an ESP3 CO_RD_IDBASE at 57600 baud in normal and swapped pin orientation, with the bytes that come back and the decoded base ID;
- 4 s of listening on each line: a working TCM forwards every radio telegram it receives (press an EnOcean switch).

Wiring (Pi hat header pin numbers): ESP32 3V3 → pin 1, GND → pin 6, GPIO26 → pin 8, GPIO25 → pin 10. GPIO25/26 instead of 16/17 because WROVER modules use those for PSRAM.

```sh
cd spike/tcm-esp32
pio run -t upload --upload-port /dev/cu.usbserial-...
pio device monitor
```

2026-12-10: the TCM 310 hat stayed silent here as well (one line held high, no answer, no telegrams), so the hat, not the carrier's J2 wiring, was the problem.

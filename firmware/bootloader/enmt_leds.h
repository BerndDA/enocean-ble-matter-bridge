/*
 * Bootloader LED pattern for the EnMT carrier's three status LEDs (green LINK, yellow RX, red PWR).
 *
 * Copied to src/boards/ of the Adafruit nRF52 bootloader and included by boards.c in place of its
 * own led_tick()/led_state() when the board defines BOARD_LEDS_ENMT (see boards.patch).
 * The board maps LED_PRIMARY/SECONDARY/TERTIARY to green/yellow/red; all on PWM0, 1 kHz SysTick.
 *
 * The patterns fade, so they can't be mistaken for the app, which only switches its LEDs:
 *   no USB host           red breathes (2 s), e.g. on a charger or before the host enumerates
 *   UF2 drive ready       a light sweeps along the LEDs and back (1.6 s per pass), in their order
 *                         on the board (ENMT_SWEEP_ORDER; default green → yellow → red)
 *   writing a .uf2        all three pulse together (0.4 s); then the bootloader starts the app
 *   BLE DFU connected     green breathes (only boards without NO_BLE_OTA, with a SoftDevice)
 *
 * Boards with a single LED (LEDS_NUMBER 1, LED_PRIMARY; boards/promicro) get the same modes on it:
 *   no USB host           breathes (2 s)
 *   UF2 drive ready       heartbeat: two quick pulses, then a pause (1.6 s)
 *   writing a .uf2        fast pulse (0.4 s)
 *   BLE DFU connected     breathes (2 s)
 */

#ifndef ENMT_LEDS_H
#define ENMT_LEDS_H

#ifndef ENMT_LED_MAX
#define ENMT_LED_MAX 0xff // peak PWM duty (COUNTERTOP is 0xff)
#endif

// The LEDs in the order they sit on the board, for the sweep (boards/enmt: red, green, yellow)
#ifndef ENMT_SWEEP_ORDER
#define ENMT_SWEEP_ORDER LED_PRIMARY, LED_SECONDARY, LED_TERTIARY
#endif

// Peak of LED_PRIMARY on its own, e.g. a green LED much brighter than the others (boards/enmt)
#ifndef ENMT_LED_PRIMARY_MAX
#define ENMT_LED_PRIMARY_MAX ENMT_LED_MAX
#endif

enum {
  ENMT_MODE_NO_HOST = 0,
  ENMT_MODE_READY,
  ENMT_MODE_WRITING,
  ENMT_MODE_BLE,
};

static volatile uint8_t _enmt_mode = ENMT_MODE_NO_HOST;
static uint8_t _enmt_base_mode = ENMT_MODE_NO_HOST; // mode to return to after writing

// Triangle wave 0..256..0 over period ms.
static uint32_t enmt_triangle(uint32_t millis, uint32_t period) {
  uint32_t const half = period / 2;
  uint32_t phase = millis % period;
  if (phase > half) {
    phase = period - phase;
  }
  return 256 * phase / half;
}

// Brightness 0..256 of an LED to its PWM duty, squared so the fade looks even to the eye.
static uint16_t enmt_duty(uint32_t led, uint32_t level) {
  uint32_t const max = led == LED_PRIMARY ? ENMT_LED_PRIMARY_MAX : ENMT_LED_MAX;
  uint32_t const duty = level * level * max / (256 * 256);
#if LED_STATE_ON == 1
  return 0xff - duty;
#else
  return duty;
#endif
}

#if LEDS_NUMBER > 2
// Light position 0..512 (first LED of ENMT_SWEEP_ORDER 0, second 256, third 512): each LED fades
// with its distance to it.
static void enmt_sweep(uint32_t millis, uint32_t period) {
  uint32_t const pos = 2 * enmt_triangle(millis, period);
  uint32_t const center[3] = {0, 256, 512};
  uint32_t const led[3] = {ENMT_SWEEP_ORDER};

  for (int i = 0; i < 3; i++) {
    uint32_t const dist = pos > center[i] ? pos - center[i] : center[i] - pos;
    led_pwm_duty_cycle(led[i], enmt_duty(led[i], dist < 256 ? 256 - dist : 0));
  }
}

static void enmt_breathe(uint32_t millis, uint32_t period, uint32_t lit) {
  uint32_t const level = enmt_triangle(millis, period);
  led_pwm_duty_cycle(LED_PRIMARY, enmt_duty(LED_PRIMARY, lit == LED_PRIMARY ? level : 0));
  led_pwm_duty_cycle(LED_SECONDARY, enmt_duty(LED_SECONDARY, lit == LED_SECONDARY ? level : 0));
  led_pwm_duty_cycle(LED_TERTIARY, enmt_duty(LED_TERTIARY, lit == LED_TERTIARY ? level : 0));
}
#else
// Two pulses of 300 ms, then dark for the rest of the period.
static uint32_t enmt_heartbeat(uint32_t millis, uint32_t period) {
  uint32_t const phase = millis % period;
  return phase < 600 ? enmt_triangle(phase, 300) : 0;
}
#endif

#if LEDS_NUMBER > 2
void led_tick(void) {
  uint32_t const millis = _systick_count;

  switch (_enmt_mode) {
    case ENMT_MODE_READY:
      enmt_sweep(millis, 1600);
      break;

    case ENMT_MODE_WRITING: {
      uint32_t const level = enmt_triangle(millis, 400);
      led_pwm_duty_cycle(LED_PRIMARY, enmt_duty(LED_PRIMARY, level));
      led_pwm_duty_cycle(LED_SECONDARY, enmt_duty(LED_SECONDARY, level));
      led_pwm_duty_cycle(LED_TERTIARY, enmt_duty(LED_TERTIARY, level));
      break;
    }

    case ENMT_MODE_BLE:
      enmt_breathe(millis, 2000, LED_PRIMARY);
      break;

    case ENMT_MODE_NO_HOST:
    default:
      enmt_breathe(millis, 2000, LED_TERTIARY);
      break;
  }
}
#elif LEDS_NUMBER == 1
void led_tick(void) {
  uint32_t const millis = _systick_count;
  uint32_t level;

  switch (_enmt_mode) {
    case ENMT_MODE_READY:
      level = enmt_heartbeat(millis, 1600);
      break;

    case ENMT_MODE_WRITING:
      level = enmt_triangle(millis, 400);
      break;

    case ENMT_MODE_BLE:
    case ENMT_MODE_NO_HOST:
    default:
      level = enmt_triangle(millis, 2000);
      break;
  }
  led_pwm_duty_cycle(LED_PRIMARY, enmt_duty(LED_PRIMARY, level));
}
#else
#error "enmt_leds.h: LEDS_NUMBER must be 1 or 3"
#endif

void led_state(uint32_t state) {
  switch (state) {
    case STATE_BOOTLOADER_STARTED:
    case STATE_USB_UNMOUNTED:
    case STATE_BLE_DISCONNECTED:
      _enmt_base_mode = ENMT_MODE_NO_HOST;
      _enmt_mode = ENMT_MODE_NO_HOST;
      break;

    case STATE_USB_MOUNTED:
      _enmt_base_mode = ENMT_MODE_READY;
      _enmt_mode = ENMT_MODE_READY;
      break;

    case STATE_BLE_CONNECTED:
      _enmt_base_mode = ENMT_MODE_BLE;
      _enmt_mode = ENMT_MODE_BLE;
      break;

    case STATE_WRITING_STARTED:
      _enmt_mode = ENMT_MODE_WRITING;
      break;

    case STATE_WRITING_FINISHED:
      _enmt_mode = _enmt_base_mode;
      break;

    default:
      break;
  }
}

#endif // ENMT_LEDS_H

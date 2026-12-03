/*
 * Dimmed LINK and PWR LEDs of the EnMT carrier (CONFIG_GATEWAY_LED_DIM).
 *
 * Nrf::Board's LEDWidget switches its LEDs with dk_set_led(), a GPIO write. The carrier's green LED
 * is much brighter than the yellow one, and the red one a bit, so the link is built with
 * -Wl,--wrap=dk_set_led (common.cmake): "on" for LINK (LED1) and PWR (LED3) becomes PWM1 at
 * CONFIG_GATEWAY_LINK_LED_PERCENT / CONFIG_GATEWAY_PWR_LED_PERCENT duty on the same pin
 * (link_led_pwm, pwr_led_pwm in common/boards/enmt_carrier.overlay); "off" stops the PWM channel
 * and drives the pin inactive. Every other LED goes to the real dk_set_led(). Blinking, the
 * factory-reset pattern and restoring the LED states all go through dk_set_led(), so they are
 * dimmed too.
 */

#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>

#include <stdint.h>

struct dimmed_led {
	uint8_t index; /* DK_LEDn - 1 */
	uint8_t percent;
	struct pwm_dt_spec pwm;
};

static const struct dimmed_led sLeds[] = {
	{0, CONFIG_GATEWAY_LINK_LED_PERCENT, PWM_DT_SPEC_GET(DT_NODELABEL(link_led_pwm))},
	{2, CONFIG_GATEWAY_PWR_LED_PERCENT, PWM_DT_SPEC_GET(DT_NODELABEL(pwr_led_pwm))},
};

int __real_dk_set_led(uint8_t led_idx, uint32_t val);

int __wrap_dk_set_led(uint8_t led_idx, uint32_t val)
{
	for (size_t i = 0; i < ARRAY_SIZE(sLeds); i++) {
		const struct dimmed_led *led = &sLeds[i];

		if (led->index != led_idx || !pwm_is_ready_dt(&led->pwm)) {
			continue;
		}
		uint32_t pulse = val ? (uint32_t)((uint64_t)led->pwm.period * led->percent / 100) : 0;

		return pwm_set_pulse_dt(&led->pwm, pulse);
	}
	return __real_dk_set_led(led_idx, val);
}

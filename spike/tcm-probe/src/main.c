/*
 * TCM 515 probe for the EnMT carrier: line levels on the TCM pins, a reset pulse, and an ESP3
 * CO_RD_IDBASE at 57600 and 460800 baud in both pin orientations. Prints over USB, every 4 s.
 *   P0.09 nRF TX -> TCM pad 20 RX, P0.10 nRF RX <- TCM pad 21 TX, P0.31 -> TCM pad 24 nRESET
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <hal/nrf_gpio.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/reboot.h>

/* 'b' on the console: restart into the UF2 drive (GPREGRET 0x57, as `gateway bootloader`) */
static void check_bootloader_key(void)
{
	const struct device *con = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));
	unsigned char c;

	while (uart_poll_in(con, &c) == 0) {
		if (c == 'b') {
			printk("Restarting into the UF2 bootloader\n");
			k_msleep(100);
			NRF_POWER->GPREGRET = 0x57;
			sys_reboot(SYS_REBOOT_COLD);
		}
	}
}

#ifdef PROBE_J2
/* External TCM (EnOcean Pi hat) on J2: pad 3 SDA = nRF TX, pad 4 SCL = nRF RX; no reset line */
#define PIN_TX  NRF_GPIO_PIN_MAP(0, 6)
#define PIN_RX  NRF_GPIO_PIN_MAP(0, 8)
#define PIN_RX_NAME "P0.08 TCM TX"
#define PIN_TX_NAME "P0.06 TCM RX"
#else
#define PIN_TX  NRF_GPIO_PIN_MAP(0, 9)
#define PIN_RX  NRF_GPIO_PIN_MAP(0, 10)
#define PIN_RST NRF_GPIO_PIN_MAP(0, 31)
#define PIN_RX_NAME "P0.10 TCM TX"
#define PIN_TX_NAME "P0.09 TCM RX"
#endif

static const uint8_t rd_idbase[] = {0x55, 0x00, 0x01, 0x00, 0x05, 0x70, 0x08, 0x38};

static int level(uint32_t pin, nrf_gpio_pin_pull_t pull)
{
	nrf_gpio_cfg_input(pin, pull);
	k_busy_wait(200);
	return nrf_gpio_pin_read(pin);
}

static void levels(const char *name, uint32_t pin)
{
	printk("  %-14s pull-down %d, none %d, pull-up %d\n", name, level(pin, NRF_GPIO_PIN_PULLDOWN),
	       level(pin, NRF_GPIO_PIN_NOPULL), level(pin, NRF_GPIO_PIN_PULLUP));
	nrf_gpio_cfg_default(pin);
}

static int uart_try(uint32_t tx, uint32_t rx, uint32_t baud_reg, const char *name)
{
	NRF_UART0->ENABLE = 0;
	nrf_gpio_pin_set(tx);
	nrf_gpio_cfg_output(tx);
	nrf_gpio_cfg_input(rx, NRF_GPIO_PIN_NOPULL);
	NRF_UART0->PSEL.TXD = tx;
	NRF_UART0->PSEL.RXD = rx;
	NRF_UART0->PSEL.RTS = 0xFFFFFFFF;
	NRF_UART0->PSEL.CTS = 0xFFFFFFFF;
	NRF_UART0->CONFIG = 0;
	NRF_UART0->BAUDRATE = baud_reg;
	NRF_UART0->ENABLE = 4;
	NRF_UART0->EVENTS_RXDRDY = 0;
	NRF_UART0->EVENTS_ERROR = 0;
	NRF_UART0->ERRORSRC = 0xF;
	NRF_UART0->TASKS_STARTRX = 1;
	NRF_UART0->TASKS_STARTTX = 1;
	for (size_t i = 0; i < sizeof(rd_idbase); i++) {
		NRF_UART0->EVENTS_TXDRDY = 0;
		NRF_UART0->TXD = rd_idbase[i];
		while (!NRF_UART0->EVENTS_TXDRDY) {
		}
	}
	NRF_UART0->TASKS_STOPTX = 1;

	uint8_t buf[32];
	int n = 0;
	int64_t end = k_uptime_get() + 300;
	while (k_uptime_get() < end && n < (int)sizeof(buf)) {
		if (NRF_UART0->EVENTS_RXDRDY) {
			NRF_UART0->EVENTS_RXDRDY = 0;
			buf[n++] = NRF_UART0->RXD;
		}
		if (NRF_UART0->EVENTS_ERROR) {
			NRF_UART0->EVENTS_ERROR = 0;
			NRF_UART0->ERRORSRC = 0xF;
		}
	}
	uint32_t err = NRF_UART0->ERRORSRC;
	NRF_UART0->TASKS_STOPRX = 1;
	NRF_UART0->ENABLE = 0;
	nrf_gpio_cfg_default(tx);
	nrf_gpio_cfg_default(rx);

	printk("  %-28s %2d bytes:", name, n);
	for (int i = 0; i < n; i++) {
		printk(" %02X", buf[i]);
	}
	printk("%s\n", err ? " (UART errors)" : "");
	return n;
}

int main(void)
{
	for (int round = 1;; round++) {
		for (int i = 0; i < 40; i++) {
			check_bootloader_key();
			k_msleep(100);
		}
		printk("\n=== TCM probe, round %d ===\nIdle levels (TCM side drives -> same value with every pull):\n",
		       round);
		levels(PIN_RX_NAME, PIN_RX);
		levels(PIN_TX_NAME, PIN_TX);
#ifdef PIN_RST
		levels("P0.31 nRESET", PIN_RST);

		printk("Reset pulse on P0.31 (20 ms low), then 200 ms start-up\n");
		nrf_gpio_pin_clear(PIN_RST);
		nrf_gpio_cfg_output(PIN_RST);
		k_msleep(20);
		nrf_gpio_cfg_default(PIN_RST);
#endif
		/* The TCM sends nothing unasked after reset (except maybe a CO_READY event): listen */
		uart_try(PIN_TX, PIN_RX, UART_BAUDRATE_BAUDRATE_Baud57600, "57600");
		uart_try(PIN_TX, PIN_RX, UART_BAUDRATE_BAUDRATE_Baud57600, "57600 again");
		uart_try(PIN_TX, PIN_RX, UART_BAUDRATE_BAUDRATE_Baud460800, "460800");
		uart_try(PIN_RX, PIN_TX, UART_BAUDRATE_BAUDRATE_Baud57600, "57600 swapped");
		uart_try(PIN_RX, PIN_TX, UART_BAUDRATE_BAUDRATE_Baud460800, "460800 swapped");
	}
	return 0;
}

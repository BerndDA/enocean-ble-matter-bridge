/*
 * Status JSON and metrics of the BLE gateway. See web_status.h.
 */

#include "web_status.h"

#include "bridge_manager.h"
#include "bthome_sensor_manager.h"
#include "sensor_scanner.h"
#include "web/metrics.h"
#include "web/status_json.h"

#include <zephyr/bluetooth/addr.h>
#include <zephyr/kernel.h>

#include <stdio.h>
#include <string.h>

using Gateway::BTHomeSensorManager;
using Gateway::Web::Json;
using Gateway::Web::Labels;
using Gateway::Web::Metrics;

namespace
{

/* Copies of the tables for the JSON and the metrics (both on the Matter thread). */
BTHomeSensorManager::SensorInfo sSensors[BTHomeSensorManager::kMaxSensors];
sensor_seen sSeen[CONFIG_GATEWAY_SENSOR_SEEN_MAX];

/* "A4:C1:38:0C:54:AA" and "public"/"random" from Zephyr's "A4:C1:38:0C:54:AA (public)". */
void WriteAddress(Json &j, const bt_addr_le_t &addr)
{
	char text[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(&addr, text, sizeof(text));
	j.Str("address", text, 17);
	j.Str("addressType", addr.type == BT_ADDR_LE_PUBLIC ? "public" : "random");
}

void WriteSensors(Json &j)
{
	const BTHomeSensorManager::SensorInfo *sensors = sSensors;
	const size_t n = BTHomeSensorManager::Instance().GetSensors(sSensors, ARRAY_SIZE(sSensors));
	const int64_t now = k_uptime_get();

	j.Open("sensors", '[');
	for (size_t i = 0; i < n; i++) {
		const auto &s = sensors[i];
		const uint16_t endpoint = s.mThermostatEndpoint ? s.mThermostatEndpoint : s.mTemperatureEndpoint;
		const char *label = Nrf::BridgeManager::Instance().GetNodeLabel(endpoint);

		j.Open(nullptr, '{');
		WriteAddress(j, s.mAddr);
		j.Str("name", label ? label : "");
		j.Bool("thermostat", s.mThermostatEndpoint != 0);
		j.Int("endpoint", endpoint);
		if (!s.mThermostatEndpoint) {
			j.Int("humidityEndpoint", s.mHumidityEndpoint);
		}
		j.Bool("reachable", s.mReachable);
		if (s.mLastSeenMs > 0) {
			j.Int("lastSeenS", (now - s.mLastSeenMs) / 1000);
		} else {
			j.Null("lastSeenS");
		}
		if (s.mHasTemperature) {
			j.Int("temperature", s.mTemperature);
		} else {
			j.Null("temperature");
		}
		if (s.mHasHumidity) {
			j.Int("humidity", s.mHumidity);
		} else {
			j.Null("humidity");
		}
		j.Int("battery", s.mBattery);
		j.Close('}');
	}
	j.Close(']');
}

/* A reading's value, or null if the sensor hasn't sent it. */
void Field(Json &j, const bthome_reading &r, uint32_t field, const char *key, long long value)
{
	if (r.fields & field) {
		j.Int(key, value);
	} else {
		j.Null(key);
	}
}

void FlagField(Json &j, const bthome_reading &r, uint32_t field, const char *key, bool value)
{
	if (r.fields & field) {
		j.Bool(key, value);
	} else {
		j.Null(key);
	}
}

void WriteSeen(Json &j)
{
	const sensor_seen *seen = sSeen;
	const size_t n = sensor_scanner_get_seen(sSeen, ARRAY_SIZE(sSeen));
	const int64_t now = k_uptime_get();

	j.Open("scan", '{');
	j.Bool("running", sensor_scanner_is_scanning());
	j.Bool("active", sensor_scanner_is_active());
	j.Close('}');

	j.Open("seen", '[');
	for (size_t i = 0; i < n; i++) {
		const sensor_seen &s = seen[i];
		const bthome_reading &r = s.last;

		j.Open(nullptr, '{');
		WriteAddress(j, s.addr);
		j.Str("name", s.name);
		j.Int("rssi", s.rssi);
		j.Int("agoS", (now - s.last_seen_ms) / 1000);
		j.Int("packets", s.packets);
		j.Int("measurements", s.measurements);
		j.Int("maxGapS", s.max_gap_ms / 1000);
		Field(j, r, BTHOME_HAS_TEMPERATURE, "temperature", r.temperature_centi_c);
		Field(j, r, BTHOME_HAS_HUMIDITY, "humidity", r.humidity_centi_pct);
		Field(j, r, BTHOME_HAS_BATTERY, "battery", r.battery_pct);
		Field(j, r, BTHOME_HAS_VOLTAGE, "voltage", r.voltage_mv);
		if (r.fields & BTHOME_THERMOSTAT_FIELDS) {
			/* eQ-3 with eq3-custom-fw: the temperature above is the room temperature. */
			j.Open("thermostat", '{');
			Field(j, r, BTHOME_HAS_TEMPERATURE2, "target", r.temperature2_centi_c);
			Field(j, r, BTHOME_HAS_VALVE, "valve", r.valve_pct);
			Field(j, r, BTHOME_HAS_MODE, "mode", r.mode);
			FlagField(j, r, BTHOME_HAS_BOOST, "boost", r.boost);
			FlagField(j, r, BTHOME_HAS_WINDOW_OPEN, "windowOpen", r.window_open);
			FlagField(j, r, BTHOME_HAS_UNLOCKED, "locked", !r.unlocked);
			FlagField(j, r, BTHOME_HAS_BATTERY_LOW, "batteryLow", r.battery_low);
			FlagField(j, r, BTHOME_HAS_CONNECTED, "connected", r.connected);
			j.Close('}');
		}
		j.Close('}');
	}
	j.Close(']');
}

/* --- Metrics --- */

void AddressText(const bt_addr_le_t &addr, char (&text)[BT_ADDR_LE_STR_LEN])
{
	bt_addr_le_to_str(&addr, text, sizeof(text));
	text[17] = '\0'; /* without " (public)" */
}

uint16_t SensorEndpoint(const BTHomeSensorManager::SensorInfo &s)
{
	return s.mThermostatEndpoint ? s.mThermostatEndpoint : s.mTemperatureEndpoint;
}

const char *SensorName(const BTHomeSensorManager::SensorInfo &s)
{
	const char *label = Nrf::BridgeManager::Instance().GetNodeLabel(SensorEndpoint(s));

	return label ? label : "";
}

/* Bridged sensors: endpoint, address, Matter name. */
void WriteSensorMetrics(Metrics &m, size_t n)
{
	char address[BT_ADDR_LE_STR_LEN];

	m.Family("ble_sensor_info", "gauge");
	for (size_t i = 0; i < n; i++) {
		Labels l;

		AddressText(sSensors[i].mAddr, address);
		l.Add("endpoint", SensorEndpoint(sSensors[i]))
			.Add("address", address)
			.Add("name", SensorName(sSensors[i]))
			.Add("kind", sSensors[i].mThermostatEndpoint ? "thermostat" : "sensor");
		m.Sample("ble_sensor_info", 1, &l);
	}
	m.Family("ble_sensor_reachable", "gauge");
	for (size_t i = 0; i < n; i++) {
		Labels l;

		AddressText(sSensors[i].mAddr, address);
		l.Add("endpoint", SensorEndpoint(sSensors[i])).Add("address", address).Add("name", SensorName(sSensors[i]));
		m.Sample("ble_sensor_reachable", sSensors[i].mReachable, &l);
	}
}

/* A device heard: address, and the Matter name if it is bridged, else its advertised name. */
Labels DeviceLabels(const sensor_seen &d, size_t sensors)
{
	char address[BT_ADDR_LE_STR_LEN];
	const char *name = d.name;
	Labels l;

	for (size_t i = 0; i < sensors; i++) {
		if (bt_addr_le_eq(&sSensors[i].mAddr, &d.addr)) {
			name = SensorName(sSensors[i]);
		}
	}
	AddressText(d.addr, address);
	l.Add("address", address).Add("name", name);
	return l;
}

struct Value {
	long long mValue;
	unsigned mDecimals;
};

/* One family over the devices heard; @p value returns false for a device without a value. */
void DeviceFamily(Metrics &m, const char *name, const char *type, size_t n, size_t sensors,
		  bool (*value)(const sensor_seen &d, int64_t now, Value &out))
{
	const int64_t now = k_uptime_get();

	m.Family(name, type);
	for (size_t i = 0; i < n; i++) {
		Value v = { 0, 0 };

		if (value(sSeen[i], now, v)) {
			const Labels l = DeviceLabels(sSeen[i], sensors);
			m.Fixed(name, v.mValue, v.mDecimals, &l);
		}
	}
}

#define READING(field_, value_, decimals_)                                                                   \
	[](const sensor_seen &d, int64_t, Value &out) {                                                      \
		out = { (long long)(d.last.value_), decimals_ };                                             \
		return (d.last.fields & (field_)) != 0;                                                      \
	}

void WriteDeviceMetrics(Metrics &m, size_t n, size_t sensors)
{
	DeviceFamily(m, "ble_device_rssi_dbm", "gauge", n, sensors, [](const sensor_seen &d, int64_t, Value &out) {
		out = { d.rssi, 0 };
		return true;
	});
	DeviceFamily(m, "ble_device_last_seen_age_seconds", "gauge", n, sensors,
		     [](const sensor_seen &d, int64_t now, Value &out) {
			     out = { (now - d.last_seen_ms) / 1000, 0 };
			     return true;
		     });
	DeviceFamily(m, "ble_device_packets_total", "counter", n, sensors, [](const sensor_seen &d, int64_t, Value &out) {
		out = { d.packets, 0 };
		return true;
	});
	DeviceFamily(m, "ble_device_measurements_total", "counter", n, sensors,
		     [](const sensor_seen &d, int64_t, Value &out) {
			     out = { d.measurements, 0 };
			     return true;
		     });
	DeviceFamily(m, "ble_device_max_gap_seconds", "gauge", n, sensors, [](const sensor_seen &d, int64_t, Value &out) {
		out = { d.max_gap_ms / 1000, 0 };
		return true;
	});
	/* eQ-3 thermostats: the room temperature */
	DeviceFamily(m, "ble_device_temperature_celsius", "gauge", n, sensors,
		     READING(BTHOME_HAS_TEMPERATURE, temperature_centi_c, 2));
	DeviceFamily(m, "ble_device_humidity_percent", "gauge", n, sensors,
		     READING(BTHOME_HAS_HUMIDITY, humidity_centi_pct, 2));
	DeviceFamily(m, "ble_device_battery_percent", "gauge", n, sensors, READING(BTHOME_HAS_BATTERY, battery_pct, 0));
	DeviceFamily(m, "ble_device_battery_volts", "gauge", n, sensors, READING(BTHOME_HAS_VOLTAGE, voltage_mv, 3));
	DeviceFamily(m, "ble_thermostat_target_celsius", "gauge", n, sensors,
		     READING(BTHOME_HAS_TEMPERATURE2, temperature2_centi_c, 2));
	DeviceFamily(m, "ble_thermostat_valve_percent", "gauge", n, sensors, READING(BTHOME_HAS_VALVE, valve_pct, 0));
	DeviceFamily(m, "ble_thermostat_mode", "gauge", n, sensors, READING(BTHOME_HAS_MODE, mode, 0));
	DeviceFamily(m, "ble_thermostat_boost", "gauge", n, sensors, READING(BTHOME_HAS_BOOST, boost, 0));
	DeviceFamily(m, "ble_thermostat_window_open", "gauge", n, sensors,
		     READING(BTHOME_HAS_WINDOW_OPEN, window_open, 0));
	DeviceFamily(m, "ble_thermostat_locked", "gauge", n, sensors, [](const sensor_seen &d, int64_t, Value &out) {
		out = { !d.last.unlocked, 0 };
		return (d.last.fields & BTHOME_HAS_UNLOCKED) != 0;
	});
	DeviceFamily(m, "ble_thermostat_battery_low", "gauge", n, sensors,
		     READING(BTHOME_HAS_BATTERY_LOW, battery_low, 0));
	DeviceFamily(m, "ble_thermostat_connected", "gauge", n, sensors, READING(BTHOME_HAS_CONNECTED, connected, 0));
}

#undef READING

} /* namespace */

namespace Gateway
{

size_t WriteWebStatus(char *buf, size_t size)
{
	Json j(buf, size);

	j.Open(nullptr, '{');
	Gateway::Web::WriteCommonStatus(j);
	WriteSensors(j);
	WriteSeen(j);
	j.Close('}');
	return j.Done();
}

void WriteWebMetrics(Web::Metrics &m)
{
	const size_t sensors = BTHomeSensorManager::Instance().GetSensors(sSensors, ARRAY_SIZE(sSensors));
	const size_t seen = sensor_scanner_get_seen(sSeen, ARRAY_SIZE(sSeen));

	Web::WriteCommonMetrics(m, "ble");
	m.Gauge("ble_scan_running", sensor_scanner_is_scanning());
	m.Gauge("ble_scan_active", sensor_scanner_is_active());
	m.Gauge("ble_devices_seen", seen);
	WriteSensorMetrics(m, sensors);
	WriteDeviceMetrics(m, seen, sensors);
}

} /* namespace Gateway */

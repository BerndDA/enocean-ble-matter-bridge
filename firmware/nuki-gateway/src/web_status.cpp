/*
 * Status JSON and metrics of the Nuki gateway. See web_status.h.
 */

#include "web_status.h"

#include "bridge_manager.h"
#include "door_lock_device.h"
#include "nuki_client.h"
#include "nuki_matter.h"
#include "web/metrics.h"
#include "web/status_json.h"

#include <zephyr/bluetooth/addr.h>
#include <zephyr/kernel.h>

#include <stdio.h>

using Gateway::Web::Json;
using Gateway::Web::Labels;
using Gateway::Web::Metrics;
namespace Nuki = Gateway::Nuki;

namespace
{

/* Matter thread: the endpoints are only touched there. */
void WriteEndpoint(Json &j, chip::EndpointId endpoint)
{
	uint8_t index;
	auto *device = static_cast<DoorLockDevice *>(Nrf::BridgeManager::Instance().GetDevice(endpoint, index));

	if (!device) {
		return;
	}
	j.Open(nullptr, '{');
	j.Int("endpoint", endpoint);
	j.Str("name", device->GetNodeLabel());
	j.Str("role", device->GetRole() == DoorLockDevice::Role::Lock ? "lock" : "opener");
	j.Bool("reachable", device->GetIsReachable());
	switch (device->GetLockState()) {
	case 0: j.Str("state", "not fully locked"); break;
	case 1: j.Str("state", "locked"); break;
	case 2: j.Str("state", "unlocked"); break;
	case 3: j.Str("state", "unlatched"); break;
	default: j.Null("state"); break;
	}
	j.Close('}');
}

void WriteNuki(Json &j)
{
	Nuki::Snapshot s;
	const int64_t now = k_uptime_get();
	char text[BT_ADDR_LE_STR_LEN];

	Nuki::GetSnapshot(s);
	j.Open("nuki", '{');
	j.Bool("paired", s.mPaired);
	j.Bool("searching", s.mSearching);
	j.Bool("busy", s.mBusy);
	if (s.mPaired) {
		bt_addr_le_to_str(&s.mAddr, text, sizeof(text));
		j.Str("address", text, 17);
		j.Int("authId", s.mAuthId);
	}
	if (s.mLastBeaconMs) {
		j.Int("rssi", s.mRssi);
		j.Int("beaconAgoS", (now - s.mLastBeaconMs) / 1000);
	} else {
		j.Null("rssi");
		j.Null("beaconAgoS");
	}

	if (s.mHaveState) {
		j.Open("lock", '{');
		j.Str("state", nuki_lock_state_str(s.mState.lock_state));
		j.Int("code", s.mState.lock_state);
		j.Str("door", nuki_door_state_str(s.mState.door_state));
		j.Bool("doorSensor", s.mState.door_state != NUKI_DOOR_UNAVAILABLE && s.mState.door_state != NUKI_DOOR_NONE);
		j.Int("battery", nuki_battery_percent(s.mState.battery_raw));
		j.Bool("critical", nuki_battery_critical(s.mState.battery_raw));
		j.Bool("charging", nuki_battery_charging(s.mState.battery_raw));
		j.Int("agoS", (now - s.mStateMs) / 1000);
		j.Close('}');
	} else {
		j.Null("lock");
	}

	if (s.mHaveInfo) {
		j.Open("info", '{');
		j.Str("name", s.mInfo.name);
		snprintf(text, sizeof(text), "%08X", unsigned(s.mInfo.nuki_id));
		j.Str("nukiId", text);
		snprintf(text, sizeof(text), "%u.%u.%u", s.mInfo.firmware[0], s.mInfo.firmware[1], s.mInfo.firmware[2]);
		j.Str("firmware", text);
		snprintf(text, sizeof(text), "%u.%u", s.mInfo.hardware[0], s.mInfo.hardware[1]);
		j.Str("hardware", text);
		j.Close('}');
	} else {
		j.Null("info");
	}

	j.Int("requests", s.mRequests);
	j.Int("failures", s.mFailures);
	j.Str("lastResult", Nuki::ResultStr(s.mLastResult));
	if (s.mLastResult == Nuki::Result::LockError) {
		j.Str("lastError", nuki_error_str(s.mLastError));
	} else {
		j.Null("lastError");
	}
	j.Int("connects", s.mConnects);
	j.Int("connectFailures", s.mConnectFailures);
	if (s.mConnects) {
		snprintf(text, sizeof(text), "0x%02X", s.mLastDisconnectReason);
		j.Str("lastDisconnect", text);
	} else {
		j.Null("lastDisconnect");
	}
	j.Bool("scanning", s.mScanning);
	j.Int("advertisements", s.mAdvertisements);
	j.Int("scanError", s.mScanError);
	j.Str("name", CONFIG_GATEWAY_NUKI_NAME);
	j.Close('}');
}

/* --- Metrics --- */

void WriteNukiMetrics(Metrics &m)
{
	Nuki::Snapshot s;
	const int64_t now = k_uptime_get();

	Nuki::GetSnapshot(s);
	m.Gauge("nuki_paired", s.mPaired);
	m.Family("nuki_rssi_dbm", "gauge");
	if (s.mLastBeaconMs) {
		m.Sample("nuki_rssi_dbm", s.mRssi);
	}
	m.Family("nuki_beacon_age_seconds", "gauge");
	if (s.mLastBeaconMs) {
		m.Sample("nuki_beacon_age_seconds", (now - s.mLastBeaconMs) / 1000);
	}

	/* The lock's own state (Keyturner States); codes as in the Nuki BLE API. */
	const struct {
		const char *mName;
		long long mValue;
	} state[] = {
		{ "nuki_lock_state", s.mState.lock_state },
		{ "nuki_door_state", s.mState.door_state },
		{ "nuki_battery_percent", nuki_battery_percent(s.mState.battery_raw) },
		{ "nuki_battery_critical", nuki_battery_critical(s.mState.battery_raw) },
		{ "nuki_battery_charging", nuki_battery_charging(s.mState.battery_raw) },
		{ "nuki_state_age_seconds", (now - s.mStateMs) / 1000 },
	};

	for (const auto &v : state) {
		m.Family(v.mName, "gauge");
		if (s.mHaveState) {
			m.Sample(v.mName, v.mValue);
		}
	}

	m.Family("nuki_info", "gauge");
	if (s.mHaveInfo) {
		char text[16];
		Labels l;

		l.Add("name", s.mInfo.name);
		snprintf(text, sizeof(text), "%08X", unsigned(s.mInfo.nuki_id));
		l.Add("nuki_id", text);
		snprintf(text, sizeof(text), "%u.%u.%u", s.mInfo.firmware[0], s.mInfo.firmware[1], s.mInfo.firmware[2]);
		l.Add("firmware", text);
		snprintf(text, sizeof(text), "%u.%u", s.mInfo.hardware[0], s.mInfo.hardware[1]);
		l.Add("hardware", text);
		m.Sample("nuki_info", 1, &l);
	}

	m.Counter("nuki_requests_total", s.mRequests);
	m.Counter("nuki_request_failures_total", s.mFailures);
	m.Counter("nuki_connects_total", s.mConnects);
	m.Counter("nuki_connect_failures_total", s.mConnectFailures);
	m.Family("nuki_last_disconnect_reason", "gauge");
	if (s.mConnects) {
		m.Sample("nuki_last_disconnect_reason", s.mLastDisconnectReason);
	}
	m.Gauge("nuki_scanning", s.mScanning);
	m.Counter("nuki_advertisements_total", s.mAdvertisements);
	m.Gauge("nuki_scan_error", s.mScanError);
}

/* The Matter endpoints, front door first, then the opener. */
const chip::EndpointId kEndpoints[] = { Gateway::NukiMatter::kLockEndpointId, Gateway::NukiMatter::kOpenerEndpointId };

DoorLockDevice *Endpoint(chip::EndpointId endpoint, Labels &l)
{
	uint8_t index;
	auto *device = static_cast<DoorLockDevice *>(Nrf::BridgeManager::Instance().GetDevice(endpoint, index));

	if (device) {
		l.Add("endpoint", endpoint)
			.Add("name", device->GetNodeLabel())
			.Add("role", device->GetRole() == DoorLockDevice::Role::Lock ? "lock" : "opener");
	}
	return device;
}

void WriteEndpointMetrics(Metrics &m)
{
	m.Family("nuki_endpoint_reachable", "gauge");
	for (const auto endpoint : kEndpoints) {
		Labels l;
		const DoorLockDevice *device = Endpoint(endpoint, l);

		if (device) {
			m.Sample("nuki_endpoint_reachable", device->GetIsReachable(), &l);
		}
	}
	/* Matter DlLockState: 0 not fully locked, 1 locked, 2 unlocked, 3 unlatched; none while unknown */
	m.Family("nuki_endpoint_lock_state", "gauge");
	for (const auto endpoint : kEndpoints) {
		Labels l;
		const DoorLockDevice *device = Endpoint(endpoint, l);

		if (device && device->GetLockState() <= 3) {
			m.Sample("nuki_endpoint_lock_state", device->GetLockState(), &l);
		}
	}
}

} /* namespace */

namespace Gateway
{

size_t WriteWebStatus(char *buf, size_t size)
{
	Json j(buf, size);

	j.Open(nullptr, '{');
	Gateway::Web::WriteCommonStatus(j);
	WriteNuki(j);
	/* Front door first, then the opener */
	j.Open("endpoints", '[');
	WriteEndpoint(j, Gateway::NukiMatter::kLockEndpointId);
	WriteEndpoint(j, Gateway::NukiMatter::kOpenerEndpointId);
	j.Close(']');
	j.Close('}');
	return j.Done();
}

void WriteWebMetrics(Web::Metrics &m)
{
	Web::WriteCommonMetrics(m, "nuki");
	WriteNukiMetrics(m);
	WriteEndpointMetrics(m);
}

} /* namespace Gateway */

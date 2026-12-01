/*
 * Status JSON and metrics of the EnOcean gateway. See web_status.h.
 */

#include "web_status.h"

#include "bridge_manager.h"
#include "enocean_manager.h"
#include "matter_bridged_device.h"
#include "tcm.h"
#include "web/metrics.h"
#include "web/status_json.h"

#include <platform/CHIPDeviceLayer.h>

#include <zephyr/kernel.h>

#include <stdio.h>
#include <string.h>

using namespace chip;
using Gateway::Web::Json;
using Gateway::Web::Labels;
using Gateway::Web::Metrics;
using Gateway::EnOceanManager;
using Gateway::EnOceanUserData;
using Nrf::MatterBridgedDevice;

namespace
{

/* The device table, copied by GetDevices for the JSON and the metrics (both on the Matter thread). */
EnOceanManager::DeviceInfo sDevices[EnOceanManager::kMaxDevices];

void WriteTcm(Json &j)
{
	tcm_info info;
	char text[16];

	tcm_get_info(&info);
	j.Open("tcm", '{');
	j.Bool("ok", info.base_id != 0);
	snprintf(text, sizeof(text), "%u.%u.%u.%u", info.app_version[0], info.app_version[1], info.app_version[2],
		 info.app_version[3]);
	j.Str("app", text);
	snprintf(text, sizeof(text), "%08X", unsigned(info.base_id));
	j.Str("baseId", text);
	j.Int("changesLeft", info.base_id_changes_left);
	j.Int("received", info.stats.packets);
	j.Int("crcErrors", info.stats.header_crc_errors + info.stats.data_crc_errors);
	j.Int("overruns", info.rx_overruns);
	j.Int("sent", info.sent);
	j.Int("sendErrors", info.send_errors);
	j.Close('}');
}

void WriteDevices(Json &j)
{
	EnOceanManager::DeviceInfo *devices = sDevices;
	const size_t n = EnOceanManager::Instance().GetDevices(devices, ARRAY_SIZE(sDevices));
	const int64_t now = k_uptime_get();
	char text[12];

	j.Open("devices", '[');
	for (size_t i = 0; i < n; i++) {
		const auto &d = devices[i];
		uint8_t index;
		const MatterBridgedDevice *device = Nrf::BridgeManager::Instance().GetDevice(d.mEndpoint, index);

		j.Open(nullptr, '{');
		snprintf(text, sizeof(text), "%08X", unsigned(d.mData.mId));
		j.Str("id", text);
		j.Int("endpoint", d.mEndpoint);
		j.Str("name", device ? device->GetNodeLabel() : "");
		j.Str("kind", d.mData.mKind == EnOceanUserData::kEltako ? "eltako" : "d2");
		j.Str("type", d.mDeviceType == MatterBridgedDevice::DeviceType::OnOffPlugInUnit ? "plug" : "light");
		j.Int("lamp", d.mData.mContact);
		j.Int("offset", d.mData.mOffset);
		if (d.mData.mContact) {
			j.Int("stepOffset", d.mData.mStepOffset);
		}
		if (d.mStateKnown) {
			j.Bool("on", d.mOn);
		} else {
			j.Null("on");
		}
		j.Int("contacts", d.mContacts);
		j.Int("contactsSeen", d.mContactsSeen);
		j.Bool("stepping", d.mStepping);
		if (d.mHasPower) {
			j.Int("powerW", d.mPowerW);
		} else {
			j.Null("powerW");
		}
		if (d.mLastSeenMs) {
			j.Int("dbm", d.mDbm);
			j.Int("lastSeenS", (now - d.mLastSeenMs) / 1000);
		} else {
			j.Null("lastSeenS");
		}
		j.Close('}');
	}
	j.Close(']');
}

const char *Kind(const EnOceanManager::DeviceInfo &d)
{
	return d.mData.mKind == EnOceanUserData::kEltako ? "eltako" : "d2";
}

const char *Type(const EnOceanManager::DeviceInfo &d)
{
	return d.mDeviceType == MatterBridgedDevice::DeviceType::OnOffPlugInUnit ? "plug" : "light";
}

const char *Name(const EnOceanManager::DeviceInfo &d)
{
	uint8_t index;
	const MatterBridgedDevice *device = Nrf::BridgeManager::Instance().GetDevice(d.mEndpoint, index);

	return device ? device->GetNodeLabel() : "";
}

/* The labels of every device sample. The endpoint tells the two lamps of an Eltako actuator apart. */
Labels DeviceLabels(const EnOceanManager::DeviceInfo &d)
{
	char id[12];
	Labels l;

	snprintf(id, sizeof(id), "%08X", unsigned(d.mData.mId));
	l.Add("endpoint", d.mEndpoint).Add("id", id).Add("name", Name(d));
	return l;
}

void WriteTcmMetrics(Metrics &m)
{
	tcm_info info;
	char text[16];
	Labels l;

	tcm_get_info(&info);
	m.Gauge("enocean_tcm_up", info.base_id != 0);
	snprintf(text, sizeof(text), "%u.%u.%u.%u", info.app_version[0], info.app_version[1], info.app_version[2],
		 info.app_version[3]);
	l.Add("app_version", text);
	snprintf(text, sizeof(text), "%08X", unsigned(info.base_id));
	l.Add("base_id", text);
	m.Info("enocean_tcm_info", l);
	m.Gauge("enocean_tcm_base_id_changes_left", info.base_id_changes_left);
	m.Counter("enocean_tcm_received_telegrams_total", info.stats.packets);

	Labels header, data;
	header.Add("part", "header");
	data.Add("part", "data");
	m.Family("enocean_tcm_crc_errors_total", "counter");
	m.Sample("enocean_tcm_crc_errors_total", info.stats.header_crc_errors, &header);
	m.Sample("enocean_tcm_crc_errors_total", info.stats.data_crc_errors, &data);

	m.Counter("enocean_tcm_rx_overruns_total", info.rx_overruns);
	m.Counter("enocean_tcm_sent_telegrams_total", info.sent);
	m.Counter("enocean_tcm_send_errors_total", info.send_errors);
}

/* One family over all devices; @p value returns false for a device without a value. */
void DeviceFamily(Metrics &m, const char *name, const char *type, const EnOceanManager::DeviceInfo *devices,
		  size_t n, bool (*value)(const EnOceanManager::DeviceInfo &d, int64_t now, long long &out))
{
	const int64_t now = k_uptime_get();

	m.Family(name, type);
	for (size_t i = 0; i < n; i++) {
		long long v;

		if (value(devices[i], now, v)) {
			const Labels l = DeviceLabels(devices[i]);
			m.Sample(name, v, &l);
		}
	}
}

void WriteDeviceMetrics(Metrics &m)
{
	using Info = EnOceanManager::DeviceInfo;
	const Info *devices = sDevices;
	const size_t n = EnOceanManager::Instance().GetDevices(sDevices, ARRAY_SIZE(sDevices));

	m.Family("enocean_device_info", "gauge");
	for (size_t i = 0; i < n; i++) {
		Labels l = DeviceLabels(devices[i]);

		l.Add("kind", Kind(devices[i])).Add("type", Type(devices[i])).Add("lamp", devices[i].mData.mContact);
		m.Sample("enocean_device_info", 1, &l);
	}
	DeviceFamily(m, "enocean_device_on", "gauge", devices, n, [](const Info &d, int64_t, long long &out) {
		out = d.mOn;
		return d.mStateKnown;
	});
	DeviceFamily(m, "enocean_device_power_watts", "gauge", devices, n, [](const Info &d, int64_t, long long &out) {
		out = d.mPowerW;
		return d.mHasPower;
	});
	DeviceFamily(m, "enocean_device_rssi_dbm", "gauge", devices, n, [](const Info &d, int64_t, long long &out) {
		out = d.mDbm;
		return d.mLastSeenMs != 0;
	});
	DeviceFamily(m, "enocean_device_last_seen_age_seconds", "gauge", devices, n,
		     [](const Info &d, int64_t now, long long &out) {
			     out = (now - d.mLastSeenMs) / 1000;
			     return d.mLastSeenMs != 0;
		     });
	DeviceFamily(m, "enocean_device_stepping", "gauge", devices, n, [](const Info &d, int64_t, long long &out) {
		out = d.mStepping;
		return true;
	});
	DeviceFamily(m, "enocean_device_telegrams_total", "counter", devices, n,
		     [](const Info &d, int64_t, long long &out) {
			     out = d.mTelegrams;
			     return true;
		     });
}

void WriteSeen(Json &j)
{
	static EnOceanManager::SeenInfo seen[EnOceanManager::kMaxSeen];
	const size_t n = EnOceanManager::Instance().GetSeen(seen, ARRAY_SIZE(seen));
	const int64_t now = k_uptime_get();
	char text[12];

	j.Open("seen", '[');
	for (size_t i = 0; i < n; i++) {
		const auto &s = seen[i];

		j.Open(nullptr, '{');
		snprintf(text, sizeof(text), "%08X", unsigned(s.mId));
		j.Str("id", text);
		snprintf(text, sizeof(text), "%02X", s.mRorg);
		j.Str("rorg", text);
		for (uint8_t b = 0; b < s.mLen && b < 4; b++) {
			snprintf(&text[2 * b], sizeof(text) - 2 * b, "%02X", s.mPayload[b]);
		}
		j.Str("data", s.mLen ? text : "");
		j.Int("dbm", s.mDbm);
		j.Int("hops", s.mRepeaters);
		j.Int("count", s.mCount);
		j.Int("repeated", s.mRepeatedCount);
		j.Int("agoS", (now - s.mLastSeenMs) / 1000);
		j.Close('}');
	}
	j.Close(']');
}

} /* namespace */

namespace Gateway
{

void WriteWebMetrics(Metrics &m)
{
	Web::WriteCommonMetrics(m, "enocean");
	WriteTcmMetrics(m);
	WriteDeviceMetrics(m);
	m.Gauge("enocean_seen_senders", EnOceanManager::Instance().GetSeenCount());
}

size_t WriteWebStatus(char *buf, size_t size)
{
	Json j(buf, size);

	j.Open(nullptr, '{');
	Gateway::Web::WriteCommonStatus(j);
	WriteTcm(j);
	WriteDevices(j);
	WriteSeen(j);
	j.Close('}');
	return j.Done();
}

} /* namespace Gateway */

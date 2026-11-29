/*
 * Copyright (c) 2023 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include "ble_bridged_device_factory.h"
#include "bridge_manager.h"
#include "bridge_storage_manager.h"

#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace Nrf;

BleBridgedDeviceFactory::BridgedDeviceFactory &BleBridgedDeviceFactory::GetBridgedDeviceFactory()
{
	auto checkUniqueID = [](const char *uniqueID) {
		/* If node uniqueID is provided it must fit the maximum defined length */
		if (!uniqueID || (uniqueID && (strnlen(uniqueID,Nrf::MatterBridgedDevice::kUniqueIDSize) < Nrf::MatterBridgedDevice::kUniqueIDSize))) {
			return true;
		}
		return false;
	};

	auto checkLabel = [](const char *nodeLabel) {
		/* If node label is provided it must fit the maximum defined length */
		if (!nodeLabel || (nodeLabel && (strnlen(nodeLabel,Nrf::MatterBridgedDevice::kNodeLabelSize) < MatterBridgedDevice::kNodeLabelSize))) {
			return true;
		}
		return false;
	};

	static BridgedDeviceFactory sBridgedDeviceFactory{
		/* eQ-3 thermostats, bridged from their BTHome broadcasts. */
		{ MatterBridgedDevice::DeviceType::Thermostat,
		  [checkUniqueID, checkLabel](const char *uniqueID,
					      const char *nodeLabel) -> Nrf::MatterBridgedDevice * {
			  if (!checkUniqueID(uniqueID) || !checkLabel(nodeLabel)) {
				  return nullptr;
			  }
			  return chip::Platform::New<ThermostatDevice>(uniqueID, nodeLabel);
		  } },
#ifdef CONFIG_BRIDGE_HUMIDITY_SENSOR_BRIDGED_DEVICE
		{ MatterBridgedDevice::DeviceType::HumiditySensor,
		  [checkUniqueID, checkLabel](const char *uniqueID,
					      const char *nodeLabel) -> Nrf::MatterBridgedDevice * {
			  if (!checkUniqueID(uniqueID) || !checkLabel(nodeLabel)) {
				  return nullptr;
			  }
			  return chip::Platform::New<HumiditySensorDevice>(uniqueID, nodeLabel);
		  } },
#endif
#ifdef CONFIG_BRIDGE_TEMPERATURE_SENSOR_BRIDGED_DEVICE
		{ MatterBridgedDevice::DeviceType::TemperatureSensor,
		  [checkUniqueID, checkLabel](const char *uniqueID,
					      const char *nodeLabel) -> Nrf::MatterBridgedDevice * {
			  if (!checkUniqueID(uniqueID) || !checkLabel(nodeLabel)) {
				  return nullptr;
			  }
			  return chip::Platform::New<TemperatureSensorDevice>(uniqueID, nodeLabel);
		  } },
#endif
	};
	return sBridgedDeviceFactory;
}

CHIP_ERROR BleBridgedDeviceFactory::RemoveDevice(int endpointId)
{
	uint8_t index;
	uint8_t count = 0;
	uint8_t indexes[BridgeManager::kMaxBridgedDevices] = { 0 };

	CHIP_ERROR err = BridgeManager::Instance().RemoveBridgedDevice(endpointId, index);

	if (CHIP_NO_ERROR != err) {
		LOG_ERR("Failed to remove bridged device");
		return err;
	}

	err = BridgeManager::Instance().GetDevicesIndexes(indexes, sizeof(indexes), count);
	if (CHIP_NO_ERROR != err) {
		LOG_ERR("Failed to get bridged devices indexes");
		return err;
	}

	/* Update the current indexes list. */
	if (!BridgeStorageManager::Instance().StoreBridgedDevicesIndexes(indexes, count)) {
		LOG_ERR("Failed to store bridged devices indexes.");
		return CHIP_ERROR_INTERNAL;
	}

	if (!BridgeStorageManager::Instance().StoreBridgedDevicesCount(count)) {
		LOG_ERR("Failed to store bridged devices count.");
		return CHIP_ERROR_INTERNAL;
	}

	if (!BridgeStorageManager::Instance().RemoveBridgedDevice(index)) {
		LOG_ERR("Failed to remove bridged device from the storage.");
		return CHIP_ERROR_INTERNAL;
	}

	return CHIP_NO_ERROR;
}

/*
 * Copyright (c) 2023 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#pragma once

#include "bridge_util.h"
#include "matter_bridged_device.h"
#include <lib/support/CHIPMem.h>

#ifdef CONFIG_BRIDGE_HUMIDITY_SENSOR_BRIDGED_DEVICE
#include "humidity_sensor.h"
#endif

#ifdef CONFIG_BRIDGE_TEMPERATURE_SENSOR_BRIDGED_DEVICE
#include "temperature_sensor.h"
#endif

#include "thermostat.h"

/*
 * Matter device objects for the devices the gateway bridges (BTHome sensors and eQ-3
 * thermostats, see BTHomeSensorManager). The GATT-connected devices of Nordic's bridge
 * sample (environmental sensor, LED button service), with their connection and pairing
 * management, were removed.
 */
namespace BleBridgedDeviceFactory
{

using DeviceType = uint16_t;
using BridgedDeviceFactory = Nrf::DeviceFactory<Nrf::MatterBridgedDevice, DeviceType, const char *, const char *>;

BridgedDeviceFactory &GetBridgedDeviceFactory();

/**
 * @brief Remove bridged device.
 *
 * @param endpointId value of endpoint id specifying the bridged device to be removed
 * @return CHIP_NO_ERROR on success
 * @return other error code on failure
 */
CHIP_ERROR RemoveDevice(int endpointId);

} /* namespace BleBridgedDeviceFactory */

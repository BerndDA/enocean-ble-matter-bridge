/*
 * Copyright (c) 2023 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include "bridge_manager.h"
#include "platform/ConfigurationManager.h"

#include "ble_bridged_device_factory.h"

#include <zephyr/shell/shell.h>

static int RemoveBridgedDeviceHandler(const struct shell *shell, size_t argc, char **argv)
{
	int endpointId = strtoul(argv[1], NULL, 0);

	if (CHIP_NO_ERROR == BleBridgedDeviceFactory::RemoveDevice(endpointId)) {
		shell_fprintf(shell, SHELL_INFO, "Done\n");
	} else {
		shell_fprintf(shell, SHELL_ERROR, "Error: device remove failed\n");
	}
	return 0;
}

static const char *GetDeviceTypeString(uint16_t deviceType)
{
	using DeviceType = Nrf::MatterBridgedDevice::DeviceType;
	switch (deviceType) {
	case DeviceType::BridgedNode:
		return "BridgedNode (0x0013)";
	case DeviceType::TemperatureSensor:
		return "TemperatureSensor (0x0302)";
	case DeviceType::HumiditySensor:
		return "HumiditySensor (0x0307)";
	case DeviceType::Thermostat:
		return "Thermostat (0x0301)";
	default:
		return "Unknown";
	}
}

static int ListBridgedDevicesHandler(const struct shell *shell, size_t argc, char **argv)
{
	shell_fprintf(shell, SHELL_INFO, "Bridged devices list:\n");
	shell_fprintf(shell, SHELL_INFO, "---------------------------------------------------------------------\n");
	shell_fprintf(shell, SHELL_INFO, "| Endpoint ID |        Name        |           Type           \n");
	shell_fprintf(shell, SHELL_INFO, "---------------------------------------------------------------------\n");

	uint8_t count = 0;
	constexpr uint16_t kMaxEndpointId = CONFIG_BRIDGE_MAX_DYNAMIC_ENDPOINTS_NUMBER;

	for (chip::EndpointId endpointId = 1; endpointId <= kMaxEndpointId; endpointId++) {
		uint16_t deviceType = 0;
		auto *provider = Nrf::BridgeManager().Instance().GetProvider(endpointId, deviceType);

		if (provider != nullptr) {
			const char *nodeLabel = Nrf::BridgeManager().Instance().GetNodeLabel(endpointId);
			if (!nodeLabel || strnlen(nodeLabel, Nrf::MatterBridgedDevice::kNodeLabelSize) == 0) {
				nodeLabel = "(no label)";
			}

			shell_fprintf(shell, SHELL_INFO, "| %-11d | %-18s | %-24s\n", endpointId, nodeLabel,
				      GetDeviceTypeString(deviceType));
			count++;
		}
	}

	if (count == 0) {
		shell_fprintf(shell, SHELL_INFO, "| No bridged devices found                                      |\n");
	}

	shell_fprintf(shell, SHELL_INFO, "---------------------------------------------------------------------\n");
	shell_fprintf(shell, SHELL_INFO, "Total: %d device(s)\n", count);

	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
	sub_matter_bridge,
	SHELL_CMD_ARG(
		remove, NULL,
		"Removes bridged device. \n"
		"Usage: remove <bridged_device_endpoint_id>\n"
		"* bridged_device_endpoint_id - the bridged device's endpoint on which it was previously created\n",
		RemoveBridgedDeviceHandler, 2, 0),
	SHELL_CMD_ARG(list, NULL,
		      "Lists all currently connected bridged devices. \n"
		      "Usage: list\n"
		      "Displays endpoint ID, node label (name), and device type for all bridged devices.\n",
		      ListBridgedDevicesHandler, 1, 0),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(matter_bridge, &sub_matter_bridge, "Matter bridge commands", NULL);

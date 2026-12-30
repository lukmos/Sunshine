/**
 * @file src/platform/windows/esp32_mouse_discovery.h
 * @brief USB CDC discovery for the ESP32 mouse.
 */
#pragma once

#include <optional>
#include <string>

namespace platf::esp32_mouse {
  /**
   * @brief Resolve exactly one connected bridge by USB VID, PID, and firmware product name.
   * @return The Windows COM port, or no value when the device could not be identified unambiguously.
   */
  std::optional<std::string> discover_port();
}  // namespace platf::esp32_mouse

/**
 * @file src/platform/windows/esp32_mouse_protocol.h
 * @brief Validation and coordinate conversion for the ESP32 bridge protocol.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

namespace platf::esp32_mouse {
  /**
   * @brief Check a Windows COM name before forming a device path.
   * @param port Name to validate.
   * @return True for COM followed by a positive decimal number.
   */
  inline bool valid_port(std::string_view port) {
    return port.size() >= 4 && port.size() <= 12 && port.starts_with("COM") &&
           port[3] >= '1' && port[3] <= '9' &&
           std::all_of(port.begin() + 4, port.end(), [](char ch) {
             return ch >= '0' && ch <= '9';
           });
  }

  /**
   * @brief Match the bridge VID/PID in a Windows USB device instance path.
   * @param id USB instance path from Windows Configuration Manager.
   * @return True for the bridge's USB hardware ID, with or without an interface token.
   */
  inline bool bridge_usb_id(std::wstring_view id) {
    constexpr std::wstring_view prefix = LR"(USB\VID_303A&PID_4005)";
    if (id.size() <= prefix.size() || (id[prefix.size()] != L'&' && id[prefix.size()] != L'\\')) {
      return false;
    }
    return std::equal(prefix.begin(), prefix.end(), id.begin(), [](wchar_t expected, wchar_t value) {
      if (value >= L'a' && value <= L'z') {
        value -= L'a' - L'A';
      }
      return expected == value;
    });
  }

  /**
   * @brief Convert a primary-screen pixel axis into the firmware's HID range.
   * @param pixel Coordinate relative to the primary-screen origin.
   * @param size Primary-screen extent, in pixels.
   * @return Normalized axis, or no value outside the primary screen. Accepts the far edge of the input surface.
   */
  inline std::optional<unsigned> normalize_axis(double pixel, int size) {
    if (size < 2 || !std::isfinite(pixel) || pixel < 0 || pixel > size) {
      return std::nullopt;
    }
    return static_cast<unsigned>(std::lround(std::min(pixel, static_cast<double>(size - 1)) * 32767 / (size - 1)));
  }
}  // namespace platf::esp32_mouse

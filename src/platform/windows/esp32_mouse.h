/**
 * @file src/platform/windows/esp32_mouse.h
 * @brief Optional Windows CDC transport for the ESP32 USB HID mouse.
 */
#pragma once

#include <string_view>

namespace platf::esp32_mouse {
  /**
   * @brief Report a transport error through Sunshine's logger.
   * @param operation The operation that failed.
   * @param error The Windows error code.
   */
  void log_error(std::string_view operation, unsigned long error);

  /**
   * @brief Submit a movement in Sunshine's virtual desktop coordinate space.
   * @param port Configured Windows COM port.
   * @param x Horizontal position relative to the virtual desktop origin.
   * @param y Vertical position relative to the virtual desktop origin.
   */
  void move_absolute(std::string_view port, float x, float y);

  /**
   * @brief Apply relative movement to the last primary-screen position.
   * @param port Configured Windows COM port.
   * @param dx Horizontal movement in pixels.
   * @param dy Vertical movement in pixels.
   */
  void move_relative(std::string_view port, int dx, int dy);

  /**
   * @brief Update one mouse button at the last known position.
   * @param port Configured Windows COM port.
   * @param mask Button bit in the USB HID mouse report.
   * @param release True for a button-up event.
   */
  void button(std::string_view port, unsigned mask, bool release);

  /**
   * @brief Accumulate Windows wheel units and emit whole HID wheel steps.
   * @param port Configured Windows COM port.
   * @param distance Wheel delta in Windows units.
   * @param horizontal True for horizontal scrolling.
   */
  void scroll(std::string_view port, int distance, bool horizontal);

  /**
   * @brief Disarm, close the COM port, and discard cached pointer state.
   */
  void stop();
}  // namespace platf::esp32_mouse

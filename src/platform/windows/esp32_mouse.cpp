/**
 * @file src/platform/windows/esp32_mouse.cpp
 * @brief Windows CDC mouse output for ESP32-S3 bridge firmware protocol v1.
 */

// standard includes
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

// platform includes
#include <windows.h>

// local includes
#include "esp32_mouse.h"
#include "esp32_mouse_discovery.h"
#include "esp32_mouse_protocol.h"

using namespace std::chrono_literals;

namespace platf::esp32_mouse {
  namespace {
    using clock_t = std::chrono::steady_clock;

    /**
     * @brief Exclusive serial connection and the last mouse state sent to it.
     */
    class transport_t {
    public:
      /**
       * @brief Stop the keepalive thread before closing the port.
       */
      ~transport_t() {
        if (keeper.joinable()) {
          keeper.request_stop();
          keeper.join();
        }
        disconnect();
      }

      /**
       * @brief Connect before the first input packet so the port has time to settle.
       * @param port COM selection.
       */
      void prepare(std::string_view port) {
        std::lock_guard lock {mutex};
        if (handle == INVALID_HANDLE_VALUE) {
          open(port);
        }
      }

      /**
       * @brief Send an absolute position after converting from virtual desktop coordinates.
       * @param port Configured port.
       * @param x Virtual desktop X.
       * @param y Virtual desktop Y.
       */
      void absolute(std::string_view port, float x, float y) {
        std::lock_guard lock {mutex};
        expire_buttons();
        const double next_x = static_cast<double>(x) + GetSystemMetrics(SM_XVIRTUALSCREEN);
        const double next_y = static_cast<double>(y) + GetSystemMetrics(SM_YVIRTUALSCREEN);
        const int width = GetSystemMetrics(SM_CXSCREEN);
        const int height = GetSystemMetrics(SM_CYSCREEN);
        if (!normalize_axis(next_x, width) || !normalize_axis(next_y, height)) {
          if (!position_warning) {
            log_outside_primary(next_x, next_y, width, height);
            position_warning = true;
          }
          disconnect();
          return;
        }
        position_warning = false;
        screen_x = next_x;
        screen_y = next_y;
        positioned = true;
        send(port);
      }

      /**
       * @brief Update the primary-screen cursor in pixel units.
       * @param port Configured port.
       * @param dx Horizontal delta.
       * @param dy Vertical delta.
       */
      void relative(std::string_view port, int dx, int dy) {
        std::lock_guard lock {mutex};
        expire_buttons();
        const int width = GetSystemMetrics(SM_CXSCREEN);
        const int height = GetSystemMetrics(SM_CYSCREEN);
        if (width < 2 || height < 2) {
          disconnect();
          return;
        }
        if (!positioned && !read_cursor_position()) {
          return;
        }
        screen_x = std::clamp(screen_x + dx, 0.0, static_cast<double>(width - 1));
        screen_y = std::clamp(screen_y + dy, 0.0, static_cast<double>(height - 1));
        send(port);
      }

      /**
       * @brief Send a button transition at the last valid position.
       * @param port Configured port.
       * @param mask HID button bit.
       * @param release True when releasing.
       */
      void set_button(std::string_view port, unsigned mask, bool release) {
        std::lock_guard lock {mutex};
        expire_buttons();
        if (!positioned && (release || !read_cursor_position())) {
          return;
        }
        const unsigned next = release ? buttons & ~mask : buttons | mask;
        if (next != buttons) {
          buttons = next;
          send(port);
        }
      }

      /**
       * @brief Send accumulated wheel movement in whole HID steps.
       * @param port Configured port.
       * @param distance Windows wheel units.
       * @param horizontal True for horizontal scrolling.
       */
      void wheel(std::string_view port, int distance, bool horizontal) {
        std::lock_guard lock {mutex};
        expire_buttons();
        if (!positioned) {
          return;
        }
        int &remainder = horizontal ? horizontal_remainder : vertical_remainder;
        const auto total = static_cast<std::int64_t>(remainder) + distance;
        const int ticks = static_cast<int>(std::clamp<std::int64_t>(total / WHEEL_DELTA, -127, 127));
        remainder = static_cast<int>(total % WHEEL_DELTA);
        if (ticks != 0) {
          send(port, horizontal ? 0 : ticks, horizontal ? ticks : 0);
        }
      }

      /**
       * @brief Close the connection without leaving held buttons.
       */
      void close() {
        std::lock_guard lock {mutex};
        disconnect();
        retry_after = {};
        position_warning = false;
      }

    private:
      std::mutex mutex;  ///< Serializes input delivery and the keepalive.
      HANDLE handle = INVALID_HANDLE_VALUE;  ///< Exclusive CDC device handle.
      clock_t::time_point last_write {};  ///< Time of the last successful protocol write.
      clock_t::time_point retry_after {};  ///< Throttles failures while receiving pointer motion.
      bool reported = false;  ///< True after writing the first mouse report on this handle.
      bool armed = false;  ///< True after sending a successful ARM command.
      bool position_warning = false;  ///< Avoid flooding logs when streaming a non-primary display.
      bool positioned = false;  ///< True before sending any positioned button event.
      double screen_x = 0;  ///< Last primary screen X, in pixels.
      double screen_y = 0;  ///< Last primary screen Y, in pixels.
      unsigned buttons = 0;  ///< Current HID button mask.
      int horizontal_remainder = 0;  ///< Unsent partial horizontal wheel step.
      int vertical_remainder = 0;  ///< Unsent partial vertical wheel step.
      std::jthread keeper;  ///< Refreshes the firmware lease only while a button is held.

      /**
       * @brief Seed the position from Windows when the first packet has no absolute coordinates.
       * @return True when the current cursor can be represented by the bridge.
       */
      bool read_cursor_position() {
        POINT cursor {};
        if (!GetCursorPos(&cursor)) {
          if (!position_warning) {
            log_error("read current cursor position", GetLastError());
            position_warning = true;
          }
          return false;
        }
        const int width = GetSystemMetrics(SM_CXSCREEN);
        const int height = GetSystemMetrics(SM_CYSCREEN);
        if (!normalize_axis(cursor.x, width) || !normalize_axis(cursor.y, height)) {
          if (!position_warning) {
            log_outside_primary(cursor.x, cursor.y, width, height);
            position_warning = true;
          }
          return false;
        }
        position_warning = false;
        screen_x = cursor.x;
        screen_y = cursor.y;
        positioned = true;
        return true;
      }

      /**
       * @brief Write one complete protocol line with the configured OS timeout.
       * @param line Protocol line, including LF.
       * @return True when the system accepted the full write.
       */
      bool write(std::string_view line) {
        const auto size = static_cast<DWORD>(line.size());
        DWORD written = 0;
        const BOOL ok = WriteFile(handle, line.data(), size, &written, nullptr);
        if (!ok || written != size) {
          log_error("write", ok ? ERROR_WRITE_FAULT : GetLastError());
          CloseHandle(handle);
          handle = INVALID_HANDLE_VALUE;
          disconnect();
          retry_after = clock_t::now() + 1s;
          return false;
        }
        last_write = clock_t::now();
        return true;
      }

      /**
       * @brief Disarm the firmware and clear all local pointer state.
       */
      void disconnect() {
        if (handle != INVALID_HANDLE_VALUE) {
          if (armed) {
            constexpr char command[] = "STOP\n";
            DWORD ignored = 0;
            WriteFile(handle, command, sizeof(command) - 1, &ignored, nullptr);
          }
          CloseHandle(handle);
          handle = INVALID_HANDLE_VALUE;
        }
        armed = false;
        reported = false;
        positioned = false;
        buttons = 0;
        horizontal_remainder = vertical_remainder = 0;
      }

      /**
       * @brief Open the configured port and assert DTR before arming.
       * @param port Valid Windows COM name.
       * @return True when the connection is ready for commands.
       */
      bool open(std::string_view port) {
        if (clock_t::now() < retry_after) {
          return false;
        }
        std::optional<std::string> discovered;
        if (port == "auto") {
          discovered = discover_port();
          if (!discovered) {
            retry_after = clock_t::now() + 1s;
            return false;
          }
          port = *discovered;
        }
        if (!valid_port(port)) {
          log_error("invalid esp32_mouse_port (use auto or COM followed by a number)", ERROR_INVALID_NAME);
          retry_after = clock_t::time_point::max();
          return false;
        }
        const std::string path = "\\\\.\\" + std::string {port};
        handle = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
          log_error("open COM port", GetLastError());
          retry_after = clock_t::now() + 1s;
          return false;
        }

        DCB config {};
        config.DCBlength = sizeof(config);
        COMMTIMEOUTS timeouts {};
        timeouts.WriteTotalTimeoutConstant = 30;
        if (!GetCommState(handle, &config)) {
          return configuration_failed();
        }
        config.BaudRate = CBR_115200;
        config.ByteSize = 8;
        config.Parity = NOPARITY;
        config.StopBits = ONESTOPBIT;
        config.fBinary = TRUE;
        config.fParity = FALSE;
        config.fOutxCtsFlow = FALSE;
        config.fOutxDsrFlow = FALSE;
        config.fDsrSensitivity = FALSE;
        config.fOutX = FALSE;
        config.fInX = FALSE;
        config.fAbortOnError = FALSE;
        config.fNull = FALSE;
        config.fErrorChar = FALSE;
        config.fDtrControl = DTR_CONTROL_ENABLE;
        config.fRtsControl = RTS_CONTROL_DISABLE;
        if (!SetCommState(handle, &config) || !SetCommTimeouts(handle, &timeouts)) {
          return configuration_failed();
        }
        log_open(port);
        // Match the test application's DTR settling interval.
        std::this_thread::sleep_for(150ms);
        if (!keeper.joinable()) {
          keeper = std::jthread {[this](std::stop_token token) {
            while (!token.stop_requested()) {
              std::this_thread::sleep_for(200ms);
              std::lock_guard lock {mutex};
              expire_buttons();
              if (!token.stop_requested() && armed && buttons != 0 && clock_t::now() - last_write >= 200ms) {
                write("KEEP\n");
              }
            }
          }};
        }
        return true;
      }

      /**
       * @brief Report a COM setup failure and reset the transport.
       * @return False, for propagation to the caller.
       */
      bool configuration_failed() {
        log_error("configure COM port", GetLastError());
        disconnect();
        retry_after = clock_t::now() + 1s;
        return false;
      }

      /**
       * @brief Forget held state after the firmware lease could have expired.
       */
      void expire_buttons() {
        if (armed && clock_t::now() - last_write >= 1s) {
          buttons = 0;
        }
      }

      /**
       * @brief Send the full current pointer state and optional wheel steps.
       * @param port Configured port.
       * @param vertical Vertical wheel steps.
       * @param horizontal Horizontal wheel steps.
       */
      void send(std::string_view port, int vertical = 0, int horizontal = 0) {
        const auto x = normalize_axis(screen_x, GetSystemMetrics(SM_CXSCREEN));
        const auto y = normalize_axis(screen_y, GetSystemMetrics(SM_CYSCREEN));
        if (!x || !y) {
          disconnect();
          return;
        }
        if (handle == INVALID_HANDLE_VALUE && !open(port)) {
          // A later reconnection must not replay a press from a failed write.
          buttons = 0;
          return;
        }
        if (!armed || clock_t::now() - last_write >= 500ms) {
          if (!write("ARM 1\n")) {
            return;
          }
          armed = true;
        }
        char line[48];
        std::snprintf(line, sizeof(line), "M %u %u %u %d %d\n", *x, *y, buttons, vertical, horizontal);
        if (write(line) && !reported) {
          log_first_report(*x, *y);
          reported = true;
        }
      }
    };

    transport_t transport;  ///< Windows host mouse transport.
  }  // namespace

  void prepare(std::string_view port) {
    transport.prepare(port);
  }

  void move_absolute(std::string_view port, float x, float y) {
    transport.absolute(port, x, y);
  }

  void move_relative(std::string_view port, int dx, int dy) {
    transport.relative(port, dx, dy);
  }

  void button(std::string_view port, unsigned mask, bool release) {
    transport.set_button(port, mask, release);
  }

  void scroll(std::string_view port, int distance, bool horizontal) {
    transport.wheel(port, distance, horizontal);
  }

  void stop() {
    transport.close();
  }
}  // namespace platf::esp32_mouse

/**
 * @file src/platform/windows/esp32_mouse_discovery.cpp
 * @brief Windows SetupAPI enumeration for the ESP32 bridge.
 */

// standard includes
#include <cwchar>

// platform includes
#include <windows.h>

// Configuration Manager and SetupAPI depend on the base Windows types.
#include <cfgmgr32.h>
#include <setupapi.h>

// Instantiate the device class and property GUIDs in this translation unit.
#include <initguid.h>

// Device GUID declarations must follow initguid.h.
#include <devguid.h>
#include <devpkey.h>

// local includes
#include "esp32_mouse.h"
#include "esp32_mouse_discovery.h"
#include "esp32_mouse_protocol.h"

namespace platf::esp32_mouse {
  namespace {
    /**
     * @brief Check the USB product descriptor on the serial function or its composite parent.
     * @param node Windows device instance for the serial function.
     * @return True when the USB identity belongs to the bridge firmware.
     */
    bool is_bridge(DEVINST node) {
      wchar_t id[MAX_DEVICE_ID_LEN] {};
      if (CM_Get_Device_IDW(node, id, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS || !bridge_usb_id(id)) {
        return false;
      }

      for (unsigned level = 0; level < 2; ++level) {
        wchar_t description[128] {};
        DEVPROPTYPE type = 0;
        ULONG size = sizeof(description);
        if (CM_Get_DevNode_PropertyW(node, &DEVPKEY_Device_BusReportedDeviceDesc, &type, reinterpret_cast<BYTE *>(description), &size, 0) == CR_SUCCESS && type == DEVPROP_TYPE_STRING && size >= sizeof(wchar_t) && size <= sizeof(description) && size % sizeof(wchar_t) == 0 && description[size / sizeof(wchar_t) - 1] == L'\0' && std::wstring_view {description} == L"Sunshine USB HID Bridge (dev)") {
          return true;
        }
        DEVINST parent;
        if (CM_Get_Parent(&parent, node, 0) != CR_SUCCESS) {
          break;
        }
        node = parent;
      }
      return false;
    }

    /**
     * @brief Read a valid COM name from a device's registry key.
     * @param devices Enumeration containing the device.
     * @param device The selected Windows device record.
     * @return A COM device name, or no value when not readable.
     */
    std::optional<std::string> read_port(HDEVINFO devices, SP_DEVINFO_DATA &device) {
      const HKEY key = SetupDiOpenDevRegKey(devices, &device, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_QUERY_VALUE);
      if (key == INVALID_HANDLE_VALUE) {
        return std::nullopt;
      }
      char name[16] {};
      DWORD size = sizeof(name);
      const auto status = RegGetValueA(key, nullptr, "PortName", RRF_RT_REG_SZ, nullptr, name, &size);
      RegCloseKey(key);
      if (status != ERROR_SUCCESS || !valid_port(name)) {
        return std::nullopt;
      }
      return std::string {name};
    }
  }  // namespace

  std::optional<std::string> discover_port() {
    const HDEVINFO devices = SetupDiGetClassDevsW(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (devices == INVALID_HANDLE_VALUE) {
      log_error("enumerate COM ports", GetLastError());
      return std::nullopt;
    }

    std::optional<std::string> result;
    DWORD error = ERROR_SUCCESS;
    for (DWORD index = 0;; ++index) {
      SP_DEVINFO_DATA device {};
      device.cbSize = sizeof(device);
      if (!SetupDiEnumDeviceInfo(devices, index, &device)) {
        const auto code = GetLastError();
        if (code != ERROR_NO_MORE_ITEMS) {
          error = code;
        }
        break;
      }
      if (!is_bridge(device.DevInst)) {
        continue;
      }
      const auto port = read_port(devices, device);
      if (!port || (result && result != port)) {
        error = port ? ERROR_DUP_NAME : ERROR_INVALID_NAME;
        break;
      }
      result = port;
    }
    SetupDiDestroyDeviceInfoList(devices);
    if (error != ERROR_SUCCESS) {
      log_error("resolve a unique ESP32 CDC port (use an explicit COM number for multiple boards)", error);
      return std::nullopt;
    }
    if (!result) {
      log_error("find the ESP32 USB HID Bridge on the native USB port", ERROR_NOT_FOUND);
    }
    return result;
  }
}  // namespace platf::esp32_mouse

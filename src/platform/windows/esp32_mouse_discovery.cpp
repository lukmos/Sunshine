/**
 * @file src/platform/windows/esp32_mouse_discovery.cpp
 * @brief Windows SetupAPI enumeration for the ESP32 bridge.
 */

// standard includes
#include <cwchar>
#include <set>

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
#include <ntddser.h>

// local includes
#include "esp32_mouse.h"
#include "esp32_mouse_discovery.h"
#include "esp32_mouse_protocol.h"

namespace platf::esp32_mouse {
  namespace {
    /**
     * @brief Identify the native CDC function independently of the bus-reported product label.
     * @param devices Enumeration containing the device.
     * @param device The serial device instance to check.
     * @return True when a Windows instance or hardware ID reports the bridge's USB VID and PID.
     */
    bool has_bridge_hardware_id(HDEVINFO devices, SP_DEVINFO_DATA &device) {
      wchar_t id[MAX_DEVICE_ID_LEN] {};
      if (CM_Get_Device_IDW(device.DevInst, id, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS && bridge_usb_id(id)) {
        return true;
      }
      wchar_t hardware_ids[512] {};
      DWORD type = 0;
      if (!SetupDiGetDeviceRegistryPropertyW(devices, &device, SPDRP_HARDWAREID, &type, reinterpret_cast<BYTE *>(hardware_ids), sizeof(hardware_ids), nullptr) || type != REG_MULTI_SZ) {
        return false;
      }
      const std::wstring_view list {hardware_ids, std::size(hardware_ids)};
      for (size_t start = 0, end; start < list.size() && list[start] != L'\0'; start = end + 1) {
        end = list.find(L'\0', start);
        if (end == list.npos) {
          break;
        }
        if (bridge_usb_id(list.substr(start, end - start))) {
          return true;
        }
      }
      return false;
    }

    /**
     * @brief Check the USB product descriptor on the serial function or its composite parent.
     * @param node Windows device instance for the serial function.
     * @return True when the product label belongs to the bridge firmware.
     */
    bool has_bridge_product(DEVINST node) {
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

    /**
     * @brief Scan either the Ports class or the registered COM device interfaces.
     * @param guid Class or interface GUID.
     * @param flags Device enumeration flags.
     * @param candidates Set of ports which report the native USB ID.
     * @param verified Ports which also report the firmware product name.
     * @return A Windows API result, ERROR_SUCCESS when enumeration completed.
     */
    DWORD scan_ports(const GUID &guid, DWORD flags, std::set<std::string> &candidates, std::set<std::string> &verified) {
      const HDEVINFO devices = SetupDiGetClassDevsW(&guid, nullptr, nullptr, flags | DIGCF_PRESENT);
      if (devices == INVALID_HANDLE_VALUE) {
        return GetLastError();
      }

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
        if (!has_bridge_hardware_id(devices, device)) {
          continue;
        }
        if (const auto port = read_port(devices, device)) {
          candidates.insert(*port);
          if (has_bridge_product(device.DevInst)) {
            verified.insert(*port);
          }
        }
      }
      SetupDiDestroyDeviceInfoList(devices);
      return error;
    }
  }  // namespace

  std::optional<std::string> discover_port() {
    std::set<std::string> candidates;
    std::set<std::string> verified;
    const DWORD class_result = scan_ports(GUID_DEVCLASS_PORTS, 0, candidates, verified);
    const DWORD interface_result = scan_ports(GUID_DEVINTERFACE_COMPORT, DIGCF_DEVICEINTERFACE, candidates, verified);
    if (class_result != ERROR_SUCCESS && interface_result != ERROR_SUCCESS) {
      log_error("enumerate COM ports", class_result);
      return std::nullopt;
    }
    if (verified.size() == 1) {
      return *verified.begin();
    }
    if (candidates.size() == 1) {
      log_auto_usb_match(*candidates.begin());
      return *candidates.begin();
    }
    if (candidates.empty()) {
      log_error("find the native CDC port with USB VID_303A and PID_4005 (check the OTG connection or set COM explicitly)", ERROR_NOT_FOUND);
    } else {
      log_error("select between multiple ESP32 CDC ports (set an explicit COM number)", ERROR_DUP_NAME);
    }
    return std::nullopt;
  }
}  // namespace platf::esp32_mouse

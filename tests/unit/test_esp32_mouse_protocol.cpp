/**
 * @file tests/unit/test_esp32_mouse_protocol.cpp
 * @brief Verify ESP32 bridge coordinate conversion and COM device validation.
 */

// test includes
#include "../tests_common.h"

// standard includes
#include <limits>

// local includes
#include "src/platform/windows/esp32_mouse_protocol.h"

TEST(Esp32MouseProtocol, ValidatesComDeviceName) {
  using platf::esp32_mouse::valid_port;

  EXPECT_TRUE(valid_port("COM5"));
  EXPECT_TRUE(valid_port("COM123"));
  EXPECT_FALSE(valid_port(""));
  EXPECT_FALSE(valid_port("COM"));
  EXPECT_FALSE(valid_port("COM0"));
  EXPECT_FALSE(valid_port("COM05"));
  EXPECT_FALSE(valid_port("COM5x"));
  EXPECT_FALSE(valid_port("COM1234567890"));
  EXPECT_FALSE(valid_port(R"(\\.\COM5)"));
}

TEST(Esp32MouseProtocol, MapsPrimaryDisplayEdgesAndCenter) {
  using platf::esp32_mouse::normalize_axis;

  EXPECT_EQ(normalize_axis(0, 2340), 0u);
  EXPECT_EQ(normalize_axis(585, 2340), 8195u);
  EXPECT_EQ(normalize_axis(1169.5, 2340), 16384u);
  EXPECT_EQ(normalize_axis(2339, 2340), 32767u);
  EXPECT_EQ(normalize_axis(2340, 2340), 32767u);
  EXPECT_EQ(normalize_axis(270, 1080), 8199u);
}

TEST(Esp32MouseProtocol, RejectsInvalidOrOffScreenPositions) {
  using platf::esp32_mouse::normalize_axis;

  EXPECT_FALSE(normalize_axis(-1, 2340));
  EXPECT_FALSE(normalize_axis(2341, 2340));
  EXPECT_FALSE(normalize_axis(0, 1));
  EXPECT_FALSE(normalize_axis(0, 0));
  EXPECT_FALSE(normalize_axis(std::numeric_limits<double>::quiet_NaN(), 2340));
  EXPECT_FALSE(normalize_axis(std::numeric_limits<double>::infinity(), 2340));
}

/**
 * @brief Match the CDC device on Windows without accepting other boards or partial IDs.
 */
TEST(Esp32MouseProtocol, MatchesBridgeUsbIdentity) {
  using platf::esp32_mouse::bridge_usb_id;

  EXPECT_TRUE(bridge_usb_id(LR"(USB\VID_303A&PID_4005&MI_00\5&Example)"));
  EXPECT_TRUE(bridge_usb_id(LR"(usb\vid_303a&pid_4005\example)"));
  EXPECT_TRUE(bridge_usb_id(LR"(USB\VID_303A&PID_4005)"));
  EXPECT_FALSE(bridge_usb_id(LR"(USB\VID_303A&PID_1001&MI_00\example)"));
  EXPECT_FALSE(bridge_usb_id(LR"(USB\VID_1A86&PID_55D3\example)"));
  EXPECT_FALSE(bridge_usb_id(LR"(USB\VID_303A&PID_40050\example)"));
  EXPECT_FALSE(bridge_usb_id(LR"(HID\VID_303A&PID_4005\example)"));
  EXPECT_FALSE(bridge_usb_id(LR"(USB\VID_303A)"));
}

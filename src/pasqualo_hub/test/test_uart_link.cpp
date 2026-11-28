// Test di UartLink su una pseudo-seriale (pty): niente hardware necessario.

#include <gtest/gtest.h>
#include <poll.h>
#include <pty.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <vector>

#include "pasqualo_hub/uart_link.hpp"

extern "C" {
#include "uart-msg.h"
}

using pasqualo_hub::UartLink;

namespace
{

struct Pty
{
  int master{-1};
  int slave{-1};
  std::string slave_path;

  Pty()
  {
    char name[128];
    if (openpty(&master, &slave, name, nullptr, nullptr) == 0) {
      slave_path = name;
    }
  }
  ~Pty()
  {
    if (master >= 0) {close(master);}
    if (slave >= 0) {close(slave);}
  }

  // legge dal lato "scheda" fino al delimitatore 0x00 (escluso)
  std::vector<uint8_t> read_frame(int timeout_ms = 1000)
  {
    std::vector<uint8_t> out;
    uint8_t b;
    while (true) {
      pollfd p{master, POLLIN, 0};
      if (poll(&p, 1, timeout_ms) <= 0) {return {};}
      if (read(master, &b, 1) != 1) {return {};}
      if (b == 0x00) {return out;}
      out.push_back(b);
    }
  }
};

}  // namespace

TEST(UartLink, SendServoFrameIsDecodable)
{
  Pty pty;
  ASSERT_FALSE(pty.slave_path.empty());

  UartLink link;
  ASSERT_TRUE(link.open(pty.slave_path, 115200)) << link.last_error();

  ServoMsg m{};
  m.servo_id = 15;
  m.angle_cdeg = -1250;
  ASSERT_FALSE(link.send(MSG_ID_SERVO, m).empty());
  m.servo_id = 14;
  m.angle_cdeg = 4500;
  ASSERT_FALSE(link.send(MSG_ID_SERVO, m).empty());

  for (int i = 0; i < 2; ++i) {
    auto raw = pty.read_frame();
    ASSERT_FALSE(raw.empty());
    frame_t f{};
    ASSERT_EQ(frame_decode(raw.data(), raw.size(), &f), FRAME_OK);
    EXPECT_EQ(f.id, MSG_ID_SERVO);
    EXPECT_EQ(f.seq, i);  // seq incrementa a ogni frame
    ASSERT_EQ(f.len, sizeof(ServoMsg));
    ServoMsg got;
    std::memcpy(&got, f.payload, sizeof(got));
    EXPECT_EQ(got.servo_id, i == 0 ? 15 : 14);
    EXPECT_EQ(got.angle_cdeg, i == 0 ? -1250 : 4500);
  }
}

TEST(UartLink, ReceivesFramesAndRejectsGarbage)
{
  Pty pty;
  ASSERT_FALSE(pty.slave_path.empty());

  std::atomic<int> got{0};
  UartLink link;
  link.set_frame_callback([&](const frame_t & f) {
      if (f.id == MSG_ID_SERVO) {++got;}
    });
  ASSERT_TRUE(link.open(pty.slave_path, 115200));

  ServoMsg m{15, 100};
  uint8_t buf[FRAME_ENCODED_MAX_SIZE];
  size_t n = frame_encode(MSG_ID_SERVO, 7, &m, sizeof(m), buf);
  ASSERT_GT(n, 0u);

  const uint8_t garbage[] = {0x12, 0x34, 0x56, 0x00};
  ASSERT_EQ(write(pty.master, garbage, sizeof(garbage)), (ssize_t)sizeof(garbage));
  ASSERT_EQ(write(pty.master, buf, n), (ssize_t)n);

  for (int i = 0; i < 50 && got == 0; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  EXPECT_EQ(got, 1);
  EXPECT_EQ(link.rx_ok(), 1u);
  EXPECT_EQ(link.rx_err(), 1u);
}

TEST(UartLink, OpenMissingPortFails)
{
  UartLink link;
  EXPECT_FALSE(link.open("/dev/non_esiste", 115200));
  EXPECT_FALSE(link.healthy());
  EXPECT_FALSE(link.last_error().empty());
}

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

extern "C" {
#include "frame.h"
}

namespace pasqualo_hub
{

class UartLink
{
public:
  explicit UartLink(const std::string& device);

  ~UartLink();

  // Not copyable: two copies would close the same fd twice.
  UartLink(const UartLink &) = delete;
  UartLink & operator=(const UartLink &) = delete;

  // Blocks until a complete frame (terminated by 0x00) has been received.
  frame_status_t read_frame(frame_t & out);

private:
  // Blocks until at least one byte arrives.
  // Private: a call between two read_frame() would steal bytes from the
  // frame stream and silently cut a frame in half.
  size_t read_bytes(uint8_t * buf, size_t size);

  int fd;

  uint8_t rx_buf[256];
  size_t rx_len = 0;  // valid bytes in rx_buf
  size_t rx_pos = 0;  // first byte of rx_buf not processed yet

  uint8_t frame_buf[FRAME_ENCODED_MAX_SIZE];
  size_t frame_len = 0;
};

}  // namespace pasqualo_hub



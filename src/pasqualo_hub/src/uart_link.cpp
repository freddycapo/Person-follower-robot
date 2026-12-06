#include "pasqualo_hub/uart_link.hpp"

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>

namespace pasqualo_hub
{

// internal linkage: uart_error exists only inside this file.
namespace
{
std::runtime_error uart_error(const std::string & step, const std::string & device)
{
  return std::runtime_error(step + " " + device + ": " + std::strerror(errno));
}

}  // namespace

UartLink::UartLink(const std::string & device)
{
  fd = open(device.c_str(), O_RDWR | O_NOCTTY);
  if (fd == -1) {
    throw uart_error("open", device);
  }

  struct termios tty;
  if (tcgetattr(fd, &tty) == -1) {
    auto err = uart_error("tcgetattr", device);
    close(fd);
    throw err;
  }

  cfmakeraw(&tty);
  cfsetispeed(&tty, B921600);
  cfsetospeed(&tty, B921600);

  if (tcsetattr(fd, TCSANOW, &tty) == -1) {
    auto err = uart_error("tcsetattr", device);
    close(fd);
    throw err;
  }

  // drops trash bytes while connecting
  if (tcflush(fd, TCIFLUSH) == -1) {
    auto err = uart_error("tcflush", device);
    close(fd);
    throw err;
  }
}

UartLink::~UartLink() { close(fd); }

size_t UartLink::read_bytes(uint8_t * buf, size_t size)
{
  while (true) {
    // ::read is the POSIX read()
    ssize_t n = ::read(fd, buf, size);
    if (n >= 0) {
      return static_cast<size_t>(n);
    }
    if (errno == EINTR) {
      continue;  // if interrupted retry
    }
    throw std::runtime_error(std::string("read: ") + std::strerror(errno));
  }
}

frame_status_t UartLink::read_frame(frame_t & out)
{
  while (true) {
    // all received bytes processed: wait for new ones
    if (rx_pos == rx_len) {
      rx_len = read_bytes(rx_buf, sizeof(rx_buf));
      rx_pos = 0;
    }

    uint8_t byte = rx_buf[rx_pos];
    rx_pos++;

    if (byte != 0x00) {
      if (frame_len < sizeof(frame_buf)) {
        frame_buf[frame_len] = byte;
        frame_len++;
        continue;
      }
      // overflow
      frame_len = 0;
      return FRAME_ERR_LEN;
    }

    // 0x00: end of frame
    if (frame_len == 0) {
      continue;  // two 0x00 in a row
    }

    frame_status_t status = frame_decode(frame_buf, frame_len, &out);
    frame_len = 0;  // ready for the next frame
    return status;
  }
}

}  // namespace pasqualo_hub

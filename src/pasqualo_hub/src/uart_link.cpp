#include "pasqualo_hub/uart_link.hpp"

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <thread>

namespace pasqualo_hub
{

namespace
{

speed_t to_speed(int baud)
{
  switch (baud) {
    case 9600: return B9600;
    case 19200: return B19200;
    case 38400: return B38400;
    case 57600: return B57600;
    case 115200: return B115200;
    case 230400: return B230400;
    case 460800: return B460800;
    case 921600: return B921600;
    case 1000000: return B1000000;
    default: return 0;
  }
}

}  // namespace

UartLink::~UartLink() {close();}

bool UartLink::open(const std::string & port, int baud)
{
  close();

  const speed_t speed = to_speed(baud);
  if (speed == 0) {
    fail("baud non supportato: " + std::to_string(baud));
    return false;
  }

  int fd = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_CLOEXEC);
  if (fd < 0) {
    fail(port + ": " + std::strerror(errno));
    return false;
  }

  termios tio{};
  if (tcgetattr(fd, &tio) != 0) {
    fail(port + ": tcgetattr: " + std::strerror(errno));
    ::close(fd);
    return false;
  }
  cfmakeraw(&tio);                    // 8 bit, niente echo/traduzioni
  tio.c_cflag |= CLOCAL | CREAD;
  tio.c_cflag &= ~(CSTOPB | PARENB | CRTSCTS);  // 8N1, niente flow control
  tio.c_cc[VMIN] = 0;
  tio.c_cc[VTIME] = 0;
  cfsetispeed(&tio, speed);
  cfsetospeed(&tio, speed);
  if (tcsetattr(fd, TCSANOW, &tio) != 0) {
    fail(port + ": tcsetattr: " + std::strerror(errno));
    ::close(fd);
    return false;
  }
  tcflush(fd, TCIOFLUSH);

  fd_ = fd;
  failed_ = false;
  rx_buf_.clear();
  rx_run_ = true;
  rx_thread_ = std::thread(&UartLink::rx_loop, this);
  return true;
}

void UartLink::close()
{
  rx_run_ = false;
  if (rx_thread_.joinable()) {
    rx_thread_.join();
  }
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
}

std::string UartLink::last_error() const
{
  std::lock_guard lock(err_mutex_);
  return last_error_;
}

void UartLink::fail(const std::string & what)
{
  {
    std::lock_guard lock(err_mutex_);
    last_error_ = what;
  }
  failed_ = true;
}

std::vector<uint8_t> UartLink::send_raw(msg_id_t id, const void * payload, size_t len)
{
  std::lock_guard lock(tx_mutex_);
  if (!healthy()) {
    return {};
  }

  std::vector<uint8_t> out(FRAME_ENCODED_MAX_SIZE);
  const size_t n = frame_encode(id, seq_, payload, len, out.data());
  if (n == 0) {
    fail("frame_encode: id 0x" + to_hex({id}) + " sconosciuto o payload di dimensione errata");
    return {};
  }
  out.resize(n);
  ++seq_;

  if (gap_.count() > 0) {
    std::this_thread::sleep_until(last_tx_end_ + gap_);
  }

  size_t written = 0;
  while (written < n) {
    const ssize_t w = ::write(fd_, out.data() + written, n - written);
    if (w < 0) {
      if (errno == EINTR) {continue;}
      fail(std::string("write: ") + std::strerror(errno));
      return {};
    }
    written += static_cast<size_t>(w);
  }
  if (gap_.count() > 0) {
    tcdrain(fd_);  // aspetta che il frame sia davvero uscito dal pin
    last_tx_end_ = std::chrono::steady_clock::now();
  }
  return out;
}

void UartLink::rx_loop()
{
  uint8_t buf[256];
  while (rx_run_) {
    pollfd p{fd_, POLLIN, 0};
    const int r = ::poll(&p, 1, 100);
    if (r < 0) {
      if (errno == EINTR) {continue;}
      fail(std::string("poll: ") + std::strerror(errno));
      return;
    }
    if (r == 0) {continue;}
    if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) {
      fail("porta chiusa o scollegata");
      return;
    }
    const ssize_t n = ::read(fd_, buf, sizeof(buf));
    if (n < 0) {
      if (errno == EINTR || errno == EAGAIN) {continue;}
      fail(std::string("read: ") + std::strerror(errno));
      return;
    }
    for (ssize_t i = 0; i < n; ++i) {
      handle_byte(buf[i]);
    }
  }
}

void UartLink::handle_byte(uint8_t b)
{
  if (b != 0x00) {
    // oltre il massimo smetto di accumulare: frame_decode lo scarterà con FRAME_ERR_LEN
    if (rx_buf_.size() < FRAME_ENCODED_MAX_SIZE) {
      rx_buf_.push_back(b);
    }
    return;
  }

  // delimitatore: fine frame
  if (!rx_buf_.empty()) {
    frame_t frame{};
    if (frame_decode(rx_buf_.data(), rx_buf_.size(), &frame) == FRAME_OK) {
      ++rx_ok_;
      if (on_frame_) {on_frame_(frame);}
    } else {
      ++rx_err_;
    }
  }
  rx_buf_.clear();
}

std::string to_hex(const std::vector<uint8_t> & bytes)
{
  std::string s;
  char tmp[4];
  for (size_t i = 0; i < bytes.size(); ++i) {
    std::snprintf(tmp, sizeof(tmp), i ? " %02X" : "%02X", bytes[i]);
    s += tmp;
  }
  return s;
}

}  // namespace pasqualo_hub

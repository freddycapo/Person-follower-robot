#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// uart-lib è C puro e i suoi header non hanno extern "C"
extern "C" {
#include "frame.h"
}

namespace pasqualo_hub
{

/**
 * Seriale (termios, 8N1 raw) + framing di uart-lib (COBS + CRC16).
 *
 * - send() costruisce il frame con frame_encode e lo scrive.
 * - un thread di ricezione accumula i byte fino al delimitatore 0x00,
 *   decodifica con frame_decode e chiama il callback (o conta l'errore).
 *
 * Non si riconnette da solo: se la porta dà errore, healthy() diventa false
 * e chi la usa fa close() + open() quando vuole riprovare.
 */
class UartLink
{
public:
  using FrameCallback = std::function<void(const frame_t &)>;

  UartLink() = default;
  ~UartLink();
  UartLink(const UartLink &) = delete;
  UartLink & operator=(const UartLink &) = delete;

  /// Apre la porta. Ritorna false (e riempie last_error()) se non riesce.
  bool open(const std::string & port, int baud);
  void close();
  /// Porta aperta e nessun errore di I/O da quando è stata aperta.
  bool healthy() const {return fd_ >= 0 && !failed_;}
  std::string last_error() const;

  /// Da chiamare prima di open(): gira nel thread di ricezione.
  void set_frame_callback(FrameCallback cb) {on_frame_ = std::move(cb);}

  /// Pausa minima tra la fine di un frame e l'inizio del successivo. Serve se il
  /// firmware riceve un frame alla volta e perde quelli che arrivano attaccati.
  void set_inter_frame_gap(std::chrono::microseconds gap) {gap_ = gap;}

  /// Invia un messaggio di MSG_LIST (payload = struct packed di uart-msg.h).
  /// Ritorna i byte scritti sul filo (vuoto se errore).
  template<typename Msg>
  std::vector<uint8_t> send(msg_id_t id, const Msg & msg)
  {
    return send_raw(id, &msg, sizeof(Msg));
  }
  std::vector<uint8_t> send_raw(msg_id_t id, const void * payload, size_t len);

  uint64_t rx_ok() const {return rx_ok_;}
  uint64_t rx_err() const {return rx_err_;}

private:
  void rx_loop();
  void handle_byte(uint8_t b);
  void fail(const std::string & what);

  int fd_{-1};
  std::atomic<bool> failed_{false};
  mutable std::mutex err_mutex_;
  std::string last_error_;

  std::mutex tx_mutex_;
  uint8_t seq_{0};
  std::chrono::microseconds gap_{0};
  std::chrono::steady_clock::time_point last_tx_end_{};

  std::thread rx_thread_;
  std::atomic<bool> rx_run_{false};
  std::vector<uint8_t> rx_buf_;
  FrameCallback on_frame_;
  std::atomic<uint64_t> rx_ok_{0};
  std::atomic<uint64_t> rx_err_{0};
};

/// Byte in esadecimale, per i log ("03 40 01 ...").
std::string to_hex(const std::vector<uint8_t> & bytes);

}  // namespace pasqualo_hub

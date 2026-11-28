// hub_node: unico proprietario della UART verso la scheda.
//
// Per ora gestisce solo la testa (servo pan/tilt):
//   sub  /head/command  sensor_msgs/JointState  name = [head_pan, head_tilt], position in rad
//        pan  > 0 = testa a sinistra, tilt > 0 = testa in su
//   -> clamp ai limiti -> frame SERVO (0x40) per ciascun servo
//
// Un frame parte solo quando l'angolo di quel servo cambia (controllato a send_rate_hz,
// che quindi è anche la frequenza massima). Con keepalive_period_s > 0 l'ultimo angolo
// viene ripetuto anche se fermo; di default è 0 = mai: il firmware tiene la posizione da solo.
//
// Non manda niente finché non arriva il primo comando, così all'avvio la testa
// non scatta. Se la porta non c'è (scheda scollegata) riprova ogni reconnect_period_s.
// Con log_frames=true stampa ogni frame inviato in esadecimale.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "pasqualo_hub/uart_link.hpp"
#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/joint_state.hpp"

extern "C" {
#include "uart-msg.h"
}

using namespace std::chrono_literals;

namespace pasqualo_hub
{

namespace
{
double rad2deg(double r) {return r * 180.0 / M_PI;}
}

class HubNode : public rclcpp::Node
{
public:
  HubNode()
  : Node("hub_node")
  {
    port_ = declare_parameter("port", "/dev/ttyAMA0");
    baud_ = declare_parameter("baud", 921600);
    log_frames_ = declare_parameter("log_frames", false);
    const double rate = declare_parameter("send_rate_hz", 50.0);
    const double reconnect = declare_parameter("reconnect_period_s", 2.0);
    keepalive_ = declare_parameter("keepalive_period_s", 0.0);
    const double gap_ms = declare_parameter("inter_frame_gap_ms", 2.0);
    link_.set_inter_frame_gap(std::chrono::microseconds(std::lround(gap_ms * 1000.0)));

    pan_.name = "head_pan";
    pan_.channel = declare_parameter("pan.channel", 15);
    pan_.min_deg = declare_parameter("pan.min_deg", -40.0);
    pan_.max_deg = declare_parameter("pan.max_deg", 40.0);
    pan_.offset_deg = declare_parameter("pan.offset_deg", 0.0);
    pan_.invert = declare_parameter("pan.invert", false);

    tilt_.name = "head_tilt";
    tilt_.channel = declare_parameter("tilt.channel", 14);
    tilt_.min_deg = declare_parameter("tilt.min_deg", -15.0);
    tilt_.max_deg = declare_parameter("tilt.max_deg", 15.0);
    tilt_.offset_deg = declare_parameter("tilt.offset_deg", 0.0);
    tilt_.invert = declare_parameter("tilt.invert", false);

    link_.set_frame_callback([this](const frame_t & f) {
        RCLCPP_DEBUG(get_logger(), "rx frame id=0x%02X seq=%u len=%u", f.id, f.seq, f.len);
      });

    sub_ = create_subscription<sensor_msgs::msg::JointState>(
      "head/command", 10,
      [this](sensor_msgs::msg::JointState::ConstSharedPtr msg) {on_command(*msg);});

    send_timer_ = create_wall_timer(
      std::chrono::duration<double>(1.0 / rate), [this] {send_targets();});
    reconnect_timer_ = create_wall_timer(
      std::chrono::duration<double>(reconnect), [this] {ensure_connected();});
    stats_timer_ = create_wall_timer(10s, [this] {log_stats();});

    ensure_connected();
  }

private:
  struct Servo
  {
    std::string name;
    int channel{0};
    double min_deg{0}, max_deg{0}, offset_deg{0};
    bool invert{false};
    std::optional<double> target_deg;  // nessun comando ancora = non si invia
    std::optional<int16_t> sent_cdeg;   // ultimo valore inviato (vuoto = da inviare)
    rclcpp::Time sent_at;
  };

  void on_command(const sensor_msgs::msg::JointState & msg)
  {
    if (msg.name.size() != msg.position.size()) {
      RCLCPP_WARN_THROTTLE(
        get_logger(), *get_clock(), 2000,
        "head/command: name e position hanno lunghezze diverse, ignorato");
      return;
    }
    for (size_t i = 0; i < msg.name.size(); ++i) {
      for (Servo * s : {&pan_, &tilt_}) {
        if (msg.name[i] == s->name && std::isfinite(msg.position[i])) {
          s->target_deg = std::clamp(rad2deg(msg.position[i]), s->min_deg, s->max_deg);
        }
      }
    }
  }

  void send_targets()
  {
    if (!link_.healthy()) {return;}
    for (Servo * s : {&pan_, &tilt_}) {
      if (!s->target_deg) {continue;}
      const double deg = (s->invert ? -*s->target_deg : *s->target_deg) + s->offset_deg;
      ServoMsg m{};
      m.servo_id = static_cast<uint8_t>(s->channel);
      m.angle_cdeg = static_cast<int16_t>(std::lround(std::clamp(deg * 100.0, -32768.0, 32767.0)));

      const bool changed = s->sent_cdeg != m.angle_cdeg;
      const bool keepalive_due = keepalive_ > 0.0 && s->sent_cdeg &&
        (now() - s->sent_at).seconds() >= keepalive_;
      if (!changed && !keepalive_due) {continue;}

      const auto bytes = link_.send(MSG_ID_SERVO, m);
      if (bytes.empty()) {continue;}
      s->sent_cdeg = m.angle_cdeg;
      s->sent_at = now();
      if (log_frames_) {
        RCLCPP_INFO(
          get_logger(), "tx SERVO ch=%u angle=%.2f deg  [%s]", m.servo_id,
          m.angle_cdeg / 100.0, to_hex(bytes).c_str());
      }
    }
  }

  void ensure_connected()
  {
    if (link_.healthy()) {return;}
    if (was_connected_) {
      RCLCPP_ERROR(get_logger(), "UART persa (%s), riprovo...", link_.last_error().c_str());
      was_connected_ = false;
    }
    if (link_.open(port_, static_cast<int>(baud_))) {
      RCLCPP_INFO(get_logger(), "UART aperta: %s @ %ld", port_.c_str(), baud_);
      // dopo una riconnessione la scheda potrebbe essersi riavviata: reinvia i target
      pan_.sent_cdeg.reset();
      tilt_.sent_cdeg.reset();
      was_connected_ = true;
    } else {
      RCLCPP_WARN_THROTTLE(
        get_logger(), *get_clock(), 30000, "UART non disponibile (%s), riprovo ogni tanto",
        link_.last_error().c_str());
    }
  }

  void log_stats()
  {
    if (link_.healthy() && (link_.rx_ok() || link_.rx_err())) {
      RCLCPP_INFO(
        get_logger(), "rx frame validi: %lu, scartati: %lu",
        static_cast<unsigned long>(link_.rx_ok()), static_cast<unsigned long>(link_.rx_err()));
    }
  }

  std::string port_;
  int64_t baud_;
  bool log_frames_;
  double keepalive_;
  bool was_connected_{false};
  Servo pan_, tilt_;
  UartLink link_;

  rclcpp::Subscription<sensor_msgs::msg::JointState>::SharedPtr sub_;
  rclcpp::TimerBase::SharedPtr send_timer_, reconnect_timer_, stats_timer_;
};

}  // namespace pasqualo_hub

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<pasqualo_hub::HubNode>());
  rclcpp::shutdown();
  return 0;
}

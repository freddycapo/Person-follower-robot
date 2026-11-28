// head_keyboard: muove la testa con le frecce della tastiera (da terminale).
//
//   frecce su/giù    tilt  +/- step
//   frecce sx/dx     pan   +/- step
//   spazio o c       testa al centro (0, 0)
//   + / -            step più grande / più piccolo
//   q o Ctrl+C       esci
//
// Ogni pressione = un comando /head/command (sensor_msgs/JointState, rad).
// Va lanciato con `ros2 run` in un terminale vero (serve lo stdin), non da launch file.

#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/joint_state.hpp"

namespace
{

// terminale in modalità "un tasto alla volta, senza eco"; ripristinato all'uscita.
// ISIG resta attivo, quindi Ctrl+C funziona normalmente.
class RawTerminal
{
public:
  RawTerminal()
  {
    ok_ = tcgetattr(STDIN_FILENO, &old_) == 0;
    if (!ok_) {return;}
    termios t = old_;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
  }
  ~RawTerminal()
  {
    if (ok_) {tcsetattr(STDIN_FILENO, TCSANOW, &old_);}
  }
  bool ok() const {return ok_;}

private:
  termios old_{};
  bool ok_{false};
};

enum class Key { None, Up, Down, Left, Right, Center, Bigger, Smaller, Quit };

// legge un tasto (attende al massimo timeout_ms). Le frecce arrivano come ESC [ A/B/C/D.
Key read_key(int timeout_ms)
{
  auto get = [](int ms) -> int {
      pollfd p{STDIN_FILENO, POLLIN, 0};
      if (poll(&p, 1, ms) <= 0) {return -1;}
      unsigned char c;
      return read(STDIN_FILENO, &c, 1) == 1 ? c : -1;
    };

  const int c = get(timeout_ms);
  switch (c) {
    case -1: return Key::None;
    case ' ': case 'c': case 'C': return Key::Center;
    case '+': case '=': return Key::Bigger;
    case '-': case '_': return Key::Smaller;
    case 'q': case 'Q': return Key::Quit;
    case 0x1b: {
        if (get(20) != '[') {return Key::None;}
        switch (get(20)) {
          case 'A': return Key::Up;
          case 'B': return Key::Down;
          case 'C': return Key::Right;
          case 'D': return Key::Left;
          default: return Key::None;
        }
      }
    default: return Key::None;
  }
}

}  // namespace

class HeadKeyboard : public rclcpp::Node
{
public:
  HeadKeyboard()
  : Node("head_keyboard")
  {
    step_ = declare_parameter("step_deg", 2.0);
    pan_min_ = declare_parameter("pan_min_deg", -40.0);
    pan_max_ = declare_parameter("pan_max_deg", 40.0);
    tilt_min_ = declare_parameter("tilt_min_deg", -15.0);
    tilt_max_ = declare_parameter("tilt_max_deg", 15.0);
    pub_ = create_publisher<sensor_msgs::msg::JointState>("head/command", 10);
  }

  // ritorna false quando bisogna uscire
  bool handle(Key k)
  {
    switch (k) {
      case Key::None: return true;
      case Key::Quit: return false;
      case Key::Up: tilt_ += step_; break;
      case Key::Down: tilt_ -= step_; break;
      case Key::Left: pan_ += step_; break;
      case Key::Right: pan_ -= step_; break;
      case Key::Center: pan_ = tilt_ = 0.0; break;
      case Key::Bigger: step_ = std::min(step_ * 2.0, 32.0); show(); return true;
      case Key::Smaller: step_ = std::max(step_ / 2.0, 0.25); show(); return true;
    }
    pan_ = std::clamp(pan_, pan_min_, pan_max_);
    tilt_ = std::clamp(tilt_, tilt_min_, tilt_max_);

    sensor_msgs::msg::JointState cmd;
    cmd.header.stamp = now();
    cmd.name = {"head_pan", "head_tilt"};
    cmd.position = {pan_ * M_PI / 180.0, tilt_ * M_PI / 180.0};
    pub_->publish(cmd);
    show();
    return true;
  }

  void show() const
  {
    std::printf("\r  pan %+7.2f deg   tilt %+7.2f deg   step %5.2f deg   ", pan_, tilt_, step_);
    std::fflush(stdout);
  }

private:
  double step_, pan_min_, pan_max_, tilt_min_, tilt_max_;
  double pan_{0.0}, tilt_{0.0};
  rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr pub_;
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<HeadKeyboard>();

  RawTerminal term;
  if (!term.ok()) {
    std::fprintf(stderr, "head_keyboard: serve un terminale (usa `ros2 run`, non un launch file)\n");
    rclcpp::shutdown();
    return 1;
  }

  std::printf(
    "frecce = muovi testa | spazio = centro | +/- = step | q = esci\n"
    "(la testa non si muove finché non premi un tasto)\n");
  node->show();

  while (rclcpp::ok()) {
    if (!node->handle(read_key(100))) {break;}
    rclcpp::spin_some(node);
  }
  std::printf("\n");
  rclcpp::shutdown();
  return 0;
}

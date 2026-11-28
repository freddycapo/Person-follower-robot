// head_teleop: controller (sensor_msgs/Joy) -> testa pan/tilt.
//
// Lo stick muove la testa in velocità (lasciato lo stick, la testa resta dov'è):
//   stick destro X -> pan, stick destro Y -> tilt
//   R1 tenuto      -> velocità turbo
//   triangolo      -> testa al centro
// Pubblica /head/command (sensor_msgs/JointState, rad) solo quando il target cambia.
// Se il controller smette di pubblicare (scollegato) la testa si ferma.
//
// Indici di default = mappatura standard di game_controller_node (SDL GameController):
//   assi:    0 LX, 1 LY, 2 RX, 3 RY, 4 L2, 5 R2  (stick: su/sinistra = +1)
//   bottoni: 0 croce, 1 cerchio, 2 quadrato, 3 triangolo, 4 create, 5 PS, 6 options,
//            7 L3, 8 R3, 9 L1, 10 R1, 11-14 croce direzionale su/giù/sx/dx

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/joint_state.hpp"
#include "sensor_msgs/msg/joy.hpp"

namespace pasqualo_teleop
{

namespace
{
double deg2rad(double d) {return d * M_PI / 180.0;}
}

class HeadTeleop : public rclcpp::Node
{
public:
  HeadTeleop()
  : Node("head_teleop")
  {
    axis_pan_ = declare_parameter("axis_pan", 2);
    axis_tilt_ = declare_parameter("axis_tilt", 3);
    invert_pan_ = declare_parameter("invert_pan", false);
    invert_tilt_ = declare_parameter("invert_tilt", false);
    button_center_ = declare_parameter("button_center", 3);
    button_turbo_ = declare_parameter("button_turbo", 10);
    deadzone_ = declare_parameter("deadzone", 0.1);
    speed_ = declare_parameter("speed_deg_s", 60.0);
    turbo_speed_ = declare_parameter("turbo_speed_deg_s", 150.0);
    pan_min_ = declare_parameter("pan_min_deg", -40.0);
    pan_max_ = declare_parameter("pan_max_deg", 40.0);
    tilt_min_ = declare_parameter("tilt_min_deg", -15.0);
    tilt_max_ = declare_parameter("tilt_max_deg", 15.0);
    joy_timeout_ = declare_parameter("joy_timeout_s", 0.5);
    const double rate = declare_parameter("rate_hz", 50.0);
    dt_ = 1.0 / rate;

    pub_ = create_publisher<sensor_msgs::msg::JointState>("head/command", 10);
    sub_ = create_subscription<sensor_msgs::msg::Joy>(
      "joy", rclcpp::SensorDataQoS(),
      [this](sensor_msgs::msg::Joy::ConstSharedPtr msg) {
        joy_ = msg;
        last_joy_ = now();
      });
    timer_ = create_wall_timer(std::chrono::duration<double>(dt_), [this] {update();});

    RCLCPP_INFO(get_logger(), "head_teleop pronto: stick destro = testa, triangolo = centro");
  }

private:
  double axis(int idx, bool invert) const
  {
    if (idx < 0 || static_cast<size_t>(idx) >= joy_->axes.size()) {return 0.0;}
    double v = joy_->axes[idx];
    if (std::abs(v) < deadzone_) {return 0.0;}
    // riscalo dopo la deadzone così il movimento parte da 0 e non a scatto
    v = std::copysign((std::abs(v) - deadzone_) / (1.0 - deadzone_), v);
    return invert ? -v : v;
  }

  bool button(int idx) const
  {
    return idx >= 0 && static_cast<size_t>(idx) < joy_->buttons.size() && joy_->buttons[idx];
  }

  void update()
  {
    if (!joy_) {return;}
    if ((now() - last_joy_).seconds() > joy_timeout_) {
      RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 5000, "nessun /joy recente: testa ferma");
      return;
    }

    bool changed = false;
    if (button(button_center_)) {
      changed = pan_deg_ != 0.0 || tilt_deg_ != 0.0 || !published_once_;
      pan_deg_ = tilt_deg_ = 0.0;
    } else {
      const double v = button(button_turbo_) ? turbo_speed_ : speed_;
      const double pan = std::clamp(pan_deg_ + axis(axis_pan_, invert_pan_) * v * dt_,
                                    pan_min_, pan_max_);
      const double tilt = std::clamp(tilt_deg_ + axis(axis_tilt_, invert_tilt_) * v * dt_,
                                     tilt_min_, tilt_max_);
      changed = pan != pan_deg_ || tilt != tilt_deg_;
      pan_deg_ = pan;
      tilt_deg_ = tilt;
    }
    if (!changed) {return;}

    sensor_msgs::msg::JointState cmd;
    cmd.header.stamp = now();
    cmd.name = {"head_pan", "head_tilt"};
    cmd.position = {deg2rad(pan_deg_), deg2rad(tilt_deg_)};
    pub_->publish(cmd);
    published_once_ = true;
  }

  int axis_pan_, axis_tilt_, button_center_, button_turbo_;
  bool invert_pan_, invert_tilt_;
  double deadzone_, speed_, turbo_speed_, joy_timeout_, dt_;
  double pan_min_, pan_max_, tilt_min_, tilt_max_;
  double pan_deg_{0.0}, tilt_deg_{0.0};
  bool published_once_{false};

  sensor_msgs::msg::Joy::ConstSharedPtr joy_;
  rclcpp::Time last_joy_;
  rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr pub_;
  rclcpp::Subscription<sensor_msgs::msg::Joy>::SharedPtr sub_;
  rclcpp::TimerBase::SharedPtr timer_;
};

}  // namespace pasqualo_teleop

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<pasqualo_teleop::HeadTeleop>());
  rclcpp::shutdown();
  return 0;
}

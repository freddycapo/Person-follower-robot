// head_sweep: fa oscillare la testa di continuo, per provare i servo senza controller.
//
//   pan(t)  = pan_amplitude_deg  * sin(2*pi*t / pan_period_s)
//   tilt(t) = tilt_amplitude_deg * sin(2*pi*t / tilt_period_s)
//
// Parte da 0 (testa dritta) e accelera/rallenta dolcemente agli estremi.
// Ctrl+C per fermarlo: la testa resta dov'è.

#include <chrono>
#include <cmath>
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/joint_state.hpp"

class HeadSweep : public rclcpp::Node
{
public:
  HeadSweep()
  : Node("head_sweep")
  {
    pan_amp_ = declare_parameter("pan_amplitude_deg", 40.0);
    tilt_amp_ = declare_parameter("tilt_amplitude_deg", 15.0);
    pan_period_ = declare_parameter("pan_period_s", 6.0);
    tilt_period_ = declare_parameter("tilt_period_s", 4.0);
    const double rate = declare_parameter("rate_hz", 50.0);

    pub_ = create_publisher<sensor_msgs::msg::JointState>("head/command", 10);
    start_ = now();
    timer_ = create_wall_timer(std::chrono::duration<double>(1.0 / rate), [this] {tick();});
    RCLCPP_INFO(
      get_logger(), "sweep: pan +/-%.1f deg ogni %.1f s, tilt +/-%.1f deg ogni %.1f s",
      pan_amp_, pan_period_, tilt_amp_, tilt_period_);
  }

private:
  void tick()
  {
    const double t = (now() - start_).seconds();
    const double pan = pan_amp_ * std::sin(2.0 * M_PI * t / pan_period_);
    const double tilt = tilt_amp_ * std::sin(2.0 * M_PI * t / tilt_period_);

    sensor_msgs::msg::JointState cmd;
    cmd.header.stamp = now();
    cmd.name = {"head_pan", "head_tilt"};
    cmd.position = {pan * M_PI / 180.0, tilt * M_PI / 180.0};
    pub_->publish(cmd);
  }

  double pan_amp_, tilt_amp_, pan_period_, tilt_period_;
  rclcpp::Time start_;
  rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr pub_;
  rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<HeadSweep>());
  rclcpp::shutdown();
  return 0;
}

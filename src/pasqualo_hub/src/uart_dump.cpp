#include <cstdio>
#include <cstring>
#include <exception>

#include "pasqualo_hub/uart_link.hpp"

int main()
{
  try {
    // opens and configures the port; throws if anything fails.
    // The port is closed automatically when `link` goes out of scope.
    pasqualo_hub::UartLink link("/dev/ttyAMA0");
    printf("UART port opened\n");

    frame_t frame;
    while (true) {
      frame_status_t status = link.read_frame(frame);

      if (status != FRAME_OK) {
        printf("ERR  status=%d\n", status);
      } else if (frame.id == MSG_ID_IMU) {
        ImuMsg imu_msg;
        memcpy(&imu_msg, frame.payload, sizeof(imu_msg));

        printf(
            "seq=%3u t=%10u  acc=[%6d %6d %6d]  gyro=[%6d %6d %6d]\n", frame.seq,
            (unsigned)imu_msg.timestamp, imu_msg.ax, imu_msg.ay, imu_msg.az, imu_msg.gx,
            imu_msg.gy, imu_msg.gz);
      } else {
        printf("OK   id=0x%02X seq=%3u len=%u (not IMU)\n", frame.id, frame.seq, frame.len);
      }
      fflush(stdout);
    }
  } catch (const std::exception & e) {
    // any failure (open, termios, read) ends up here, with its message
    fprintf(stderr, "ERROR: %s\n", e.what());
    return 1;
  }

  return 0;
}

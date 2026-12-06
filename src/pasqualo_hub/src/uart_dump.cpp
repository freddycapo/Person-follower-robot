#include <fcntl.h>
#include <stdint.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

extern "C" {
#include "frame.h"
}

int main()
{
  int fd = open("/dev/ttyAMA0", O_RDWR);
  if (fd == -1) {
    printf("ERROR: %s\n", strerror(errno));
    return -1;
  } else {
    printf("UART port opened\n");
  }

  uint8_t buffer[FRAME_RAW_MAX_SIZE * 10];

  // reading port configuration
  struct termios tty;
  if (tcgetattr(fd, &tty) == -1) {
    printf("ERROR tcgetattr: %s\n", strerror(errno));
    close(fd);
    return -1;
  }

  // raw mode: disable all terminal processing on the byte stream
  cfmakeraw(&tty);
  cfsetispeed(&tty, B921600);  // input speed
  cfsetospeed(&tty, B921600);  // output speed

  // apply the configuration above to the port
  if (tcsetattr(fd, TCSANOW, &tty) == -1) {
    printf("ERROR tcsetattr: %s\n", strerror(errno));
    close(fd);
    return -1;
  }

  if (tcflush(fd, TCIFLUSH) == -1) {
    printf("ERROR tcflush: %s\n", strerror(errno));
    close(fd);
    return -1;
  }

  uint8_t frame_buf[FRAME_ENCODED_MAX_SIZE];
  size_t frame_len = 0;
  frame_t frame;

  while (true) {
    ssize_t n = read(fd, buffer, sizeof(buffer));
    if (n != -1) {
      for (ssize_t i = 0; i < n; i++) {
        uint8_t byte = buffer[i];

        if (byte != 0x00) {
          // frame byte: append it to the frame buffer
          if (frame_len < sizeof(frame_buf)) {
            frame_buf[frame_len] = byte;
            frame_len++;
          } else {
            // overflow: too many bytes without a delimiter, so this is garbage.
            // Drop it and wait for the next 0x00 to resync.
            printf("OVERFLOW: frame too long, discarded\n");
            frame_len = 0;
          }
          continue;
        }

        // byte == 0x00: end of frame
        if (frame_len == 0) {
          continue;  // two 0x00 in a row: nothing to decode
        }

        frame_status_t status = frame_decode(frame_buf, frame_len, &frame);
        if (status == FRAME_OK) {
          if (frame.id == MSG_ID_IMU) {
            ImuMsg imu_msg;
            memcpy(&imu_msg, frame.payload, sizeof(imu_msg));

            printf(
                "seq=%3u t=%10u  acc=[%6d %6d %6d]  gyro=[%6d %6d %6d]\n", frame.seq,
                (unsigned)imu_msg.timestamp, imu_msg.ax, imu_msg.ay, imu_msg.az, imu_msg.gx,
                imu_msg.gy, imu_msg.gz);
          } else {
            printf("OK   id=0x%02X seq=%3u len=%u (not IMU)\n", frame.id, frame.seq, frame.len);
          }
        } else {
          printf("ERR  status=%d (raw len=%zu)\n", status, frame_len);
        }
        frame_len = 0;  // ready for the next frame
      }
      fflush(stdout);

    } else {
      printf("ERROR: %s\n", strerror(errno));
      close(fd);
      return -1;
    }
  }

  close(fd);
  return 0;
}

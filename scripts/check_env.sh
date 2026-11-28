#!/usr/bin/env bash
# Verifica rapida dell'ambiente dentro il dev container.
# Uso: scripts/check_env.sh   (da /ws, dentro il container)
UART_DEV=${UART_DEV:-/dev/ttyAMA0}

ok()   { printf '  \e[32m✔\e[0m %s\n' "$*"; }
ko()   { printf '  \e[31m✘\e[0m %s\n' "$*"; FAIL=1; }
sec()  { printf '\n\e[1m%s\e[0m\n' "$*"; }
FAIL=0

sec "ROS 2"
command -v ros2 >/dev/null && ok "ROS_DISTRO=$ROS_DISTRO  RMW=$RMW_IMPLEMENTATION  DOMAIN=$ROS_DOMAIN_ID" || ko "ros2 non trovato"
ros2 pkg prefix camera_ros >/dev/null 2>&1 && ok "camera_ros" || ko "camera_ros mancante"
for p in nav2_bringup slam_toolbox rtabmap_ros robot_localization; do
  ros2 pkg prefix $p >/dev/null 2>&1 && ok "$p" || ko "$p mancante"
done

sec "Hailo"
if [ -e /dev/hailo0 ]; then
  ID=$(hailortcli fw-control identify 2>&1 | tr -d "\0")
  FW=$(grep -oP 'Firmware Version: \K[0-9.]+' <<<"$ID")
  LIB=$(hailortcli --version 2>/dev/null | grep -oP '[0-9]+\.[0-9]+\.[0-9]+' | head -1)
  ARCH=$(grep -oP 'Device Architecture: \K\S+' <<<"$ID")
  [ -n "$FW" ] && ok "device $ARCH, firmware $FW" || ko "identify fallito: $ID"
  [ "$FW" = "$LIB" ] && ok "libhailort $LIB = firmware" || ko "libhailort $LIB != firmware $FW (ricompila con HAILORT_VERSION=$FW)"
  python3 -c 'import hailo_platform' 2>/dev/null && ok "pyhailort (hailo_platform)" || ko "import hailo_platform fallito"
else
  ko "/dev/hailo0 assente (driver hailo_pci caricato sull'host?)"
fi

sec "Camera"
CAMS=$(cam -l 2>/dev/null | grep -E '^[0-9]+:')
[ -n "$CAMS" ] && ok "$CAMS" || ko "nessuna camera da libcamera (cam -l)"
python3 -c 'import libcamera' 2>/dev/null && ok "binding python libcamera" || ko "import libcamera fallito"

sec "Bus verso ESP32 / periferiche"
[ -r "$UART_DEV" ] && [ -w "$UART_DEV" ] && ok "UART $UART_DEV accessibile" || ko "UART $UART_DEV non accessibile"
ls /dev/i2c-* >/dev/null 2>&1 && ok "I2C: $(ls /dev/i2c-* | xargs)" || ko "nessun /dev/i2c-*"
gpiodetect >/dev/null 2>&1 && ok "GPIO: $(gpiodetect | grep -m1 pinctrl-rp1 || gpiodetect | head -1)" || ko "gpiodetect fallito"

sec "Audio"
arecord -l 2>/dev/null | grep -q '^card' && ok "capture: $(arecord -l | grep '^card' | cut -d, -f1 | xargs)" || ko "nessun dispositivo di cattura"
aplay -l 2>/dev/null | grep -q MAX98357A && ok "playback: MAX98357A" || ko "MAX98357A non visibile"
pactl info >/dev/null 2>&1 && ok "server pulse dell'host raggiungibile" || printf '  - pulse non raggiungibile (ok se usi ALSA diretto)\n'

sec "Stack voce C++"
for l in /opt/llama.cpp/lib/libllama.so /opt/whisper.cpp/lib/libwhisper.so /opt/onnxruntime/lib/libonnxruntime.so; do
  [ -e "$l" ] && ok "$l" || ko "$l mancante"
done
command -v whisper-cli >/dev/null && ok "whisper-cli" || ko "whisper-cli non nel PATH"
command -v llama-cli >/dev/null && ok "llama-cli" || ko "llama-cli non nel PATH"
pkg-config --exists libgpiodcxx alsa sndfile && ok "libgpiodcxx, alsa, sndfile (pkg-config)" || ko "librerie dev mancanti"
[ -d /models ] && ok "/models: $(ls /models | wc -l) file" || ko "/models non montato"

echo
[ $FAIL = 0 ] && printf '\e[32mTutto ok.\e[0m\n' || { printf '\e[31mCi sono problemi (vedi sopra).\e[0m\n'; exit 1; }

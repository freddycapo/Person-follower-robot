# syntax=docker/dockerfile:1.7
# =============================================================================
# Pasqualo – immagine di sviluppo (ROS 2 Jazzy / Ubuntu 24.04 / arm64, Pi 5)
#
# Stage:
#   base            ROS 2 Jazzy ros-base + toolchain
#   hailort-build   HailoRT (libhailort + hailortcli + pyhailort) da sorgente,
#                   stessa versione del driver PCIe installato sull'host
#   libcamera-build fork Raspberry Pi di libcamera (pipeline PiSP per Pi 5)
#   dev             immagine finale usata dal dev container
# =============================================================================
ARG ROS_DISTRO=jazzy

# -----------------------------------------------------------------------------
FROM ros:${ROS_DISTRO}-ros-base AS base
ENV DEBIAN_FRONTEND=noninteractive \
    LANG=C.UTF-8 LC_ALL=C.UTF-8 \
    PIP_BREAK_SYSTEM_PACKAGES=1 \
    PIP_NO_CACHE_DIR=1
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build pkg-config git curl ca-certificates \
        python3-dev python3-pip python3-venv python3-wheel python3-setuptools \
    && rm -rf /var/lib/apt/lists/*

# -----------------------------------------------------------------------------
FROM base AS hailort-build
# DEVE coincidere con la versione del driver hailo_pci sull'host
# (host: `dpkg -l hailort` / `hailortcli fw-control identify`).
ARG HAILORT_VERSION=4.20.0
RUN git clone --depth 1 --branch v${HAILORT_VERSION} https://github.com/hailo-ai/hailort.git /src/hailort
WORKDIR /src/hailort
RUN PYVER=$(python3 -c 'import sys;print(f"{sys.version_info.major}.{sys.version_info.minor}")') \
 && cmake -S . -B build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr/local \
        -DHAILO_BUILD_PYBIND=1 \
        -DPYBIND11_PYTHON_VERSION=${PYVER} \
 && cmake --build build -j"$(nproc)" \
 && DESTDIR=/staging cmake --install build
# Wheel di pyhailort (hailo_platform) per il python di sistema
RUN set -eux; \
    cd hailort/libhailort/bindings/python/platform; \
    CMAKE_BUILD_TYPE=Release CMAKE_GENERATOR=Ninja \
    LIBHAILORT_PATH=$(ls /staging/usr/local/lib/libhailort.so.* | head -1) \
    HAILORT_INCLUDE_DIR=/staging/usr/local/include \
        python3 setup.py bdist_wheel -d /staging/usr/local/wheels; \
    ls /staging/usr/local/wheels/hailort-*.whl

# -----------------------------------------------------------------------------
FROM base AS libcamera-build
ARG LIBCAMERA_REF=v0.5.2+rpt20250903
RUN apt-get update && apt-get install -y --no-install-recommends \
        meson python3-jinja2 python3-ply python3-yaml pybind11-dev \
        libyaml-dev libgnutls28-dev libssl-dev openssl libudev-dev libdw-dev \
        libunwind-dev libevent-dev nlohmann-json3-dev libboost-dev \
        libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    && rm -rf /var/lib/apt/lists/*
RUN git clone --depth 1 --branch ${LIBCAMERA_REF} https://github.com/raspberrypi/libcamera.git /src/libcamera
WORKDIR /src/libcamera
RUN meson setup build --buildtype=release --prefix=/usr/local \
        -Dpipelines=rpi/vc4,rpi/pisp -Dipas=rpi/vc4,rpi/pisp \
        -Dv4l2=true -Dgstreamer=enabled -Dpycamera=enabled \
        -Dcam=enabled -Dqcam=disabled -Dlc-compliance=disabled \
        -Dtest=false -Ddocumentation=disabled \
 && ninja -C build -j"$(nproc)" \
 && DESTDIR=/staging ninja -C build install

# -----------------------------------------------------------------------------
# Stack voce in C++: llama.cpp (LLM), whisper.cpp (STT), ONNX Runtime (wake
# word + TTS Piper/Kokoro). llama.cpp e whisper.cpp hanno ciascuno la propria
# copia di ggml, quindi stanno in prefix separati: usali in nodi (processi)
# diversi, non linkarli nello stesso eseguibile.
FROM base AS voice-build
ARG LLAMA_CPP_REF=v0.9.0
ARG WHISPER_CPP_REF=v1.9.5
ARG ONNXRUNTIME_VERSION=1.31.1
RUN git clone --depth 1 --branch ${LLAMA_CPP_REF} https://github.com/ggml-org/llama.cpp.git /src/llama.cpp \
 && cmake -S /src/llama.cpp -B /src/llama.cpp/build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/llama.cpp \
        -DGGML_NATIVE=ON -DBUILD_SHARED_LIBS=ON -DLLAMA_CURL=OFF \
        -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF \
        -DCMAKE_INSTALL_RPATH='$ORIGIN/../lib' \
 && cmake --build /src/llama.cpp/build -j"$(nproc)" \
 && DESTDIR=/staging cmake --install /src/llama.cpp/build
RUN git clone --depth 1 --branch ${WHISPER_CPP_REF} https://github.com/ggml-org/whisper.cpp.git /src/whisper.cpp \
 && cmake -S /src/whisper.cpp -B /src/whisper.cpp/build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/whisper.cpp \
        -DGGML_NATIVE=ON -DBUILD_SHARED_LIBS=ON \
        -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_EXAMPLES=ON -DWHISPER_SDL2=OFF \
        -DCMAKE_INSTALL_RPATH='$ORIGIN/../lib' \
 && cmake --build /src/whisper.cpp/build -j"$(nproc)" \
 && DESTDIR=/staging cmake --install /src/whisper.cpp/build \
 && mkdir -p /staging/opt/whisper.cpp/models \
 && cp /src/whisper.cpp/models/download-ggml-model.sh /staging/opt/whisper.cpp/models/
RUN mkdir -p /staging/opt/onnxruntime \
 && curl -fsSL https://github.com/microsoft/onnxruntime/releases/download/v${ONNXRUNTIME_VERSION}/onnxruntime-linux-aarch64-${ONNXRUNTIME_VERSION}.tgz \
    | tar -xz --strip-components=1 -C /staging/opt/onnxruntime \
 # la config CMake del tarball cerca le librerie in lib64/ e gli header in include/onnxruntime/
 && ln -s lib /staging/opt/onnxruntime/lib64 \
 && ln -s . /staging/opt/onnxruntime/include/onnxruntime

# -----------------------------------------------------------------------------
FROM base AS dev
ARG ROS_DISTRO
ARG USERNAME=dev
ARG USER_UID=1000
ARG USER_GID=1000
# GID dei gruppi device sull'host (vedi docker/.env)
ARG HOST_GPIO_GID=993
ARG HOST_I2C_GID=994
ARG HOST_SPI_GID=995
ARG HOST_RENDER_GID=105
ARG HOST_INPUT_GID=102

# --- pacchetti di sistema + ROS ----------------------------------------------
RUN apt-get update && apt-get install -y --no-install-recommends \
        # dev tools
        sudo gdb clangd clang-format ccache less vim nano htop tmux bash-completion \
        python3-colcon-common-extensions python3-colcon-mixin python3-vcstool \
        python3-rosdep python3-pytest \
        # librerie C++ generali
        libeigen3-dev libyaml-cpp-dev nlohmann-json3-dev libspdlog-dev libfmt-dev \
        libgtest-dev libgmock-dev libboost-dev \
        # hardware / bus (C++: termios per la UART, libgpiod C++, i2c-dev)
        libgpiod-dev gpiod libi2c-dev i2c-tools picocom minicom \
        usbutils pciutils v4l-utils \
        # audio (C++: ALSA, libsndfile, espeak-ng per la fonemizzazione di Piper)
        libasound2-dev alsa-utils libasound2-plugins pulseaudio-utils \
        libsndfile1-dev libespeak-ng-dev espeak-ng-data libsamplerate0-dev ffmpeg \
        # vision
        libopencv-dev python3-opencv python3-numpy \
        gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
        gstreamer1.0-plugins-bad gstreamer1.0-libav \
        # runtime di libcamera (compilata nello stage dedicato)
        python3-jinja2 python3-ply python3-yaml libyaml-0-2 libdw1 libunwind8 \
        libevent-2.1-7t64 libevent-pthreads-2.1-7t64 libgnutls30t64 libudev1 \
        # ROS 2: navigazione, localizzazione, SLAM, controllo, percezione
        ros-${ROS_DISTRO}-navigation2 ros-${ROS_DISTRO}-nav2-bringup \
        ros-${ROS_DISTRO}-robot-localization ros-${ROS_DISTRO}-slam-toolbox \
        ros-${ROS_DISTRO}-rtabmap-ros \
        ros-${ROS_DISTRO}-ros2-control ros-${ROS_DISTRO}-ros2-controllers \
        ros-${ROS_DISTRO}-xacro ros-${ROS_DISTRO}-robot-state-publisher \
        ros-${ROS_DISTRO}-joint-state-publisher \
        ros-${ROS_DISTRO}-imu-tools ros-${ROS_DISTRO}-tf2-tools \
        ros-${ROS_DISTRO}-cv-bridge ros-${ROS_DISTRO}-image-transport \
        ros-${ROS_DISTRO}-image-transport-plugins ros-${ROS_DISTRO}-vision-msgs \
        ros-${ROS_DISTRO}-camera-info-manager \
        ros-${ROS_DISTRO}-diagnostic-updater ros-${ROS_DISTRO}-diagnostic-aggregator \
        ros-${ROS_DISTRO}-foxglove-bridge ros-${ROS_DISTRO}-rosbag2-storage-mcap \
        ros-${ROS_DISTRO}-rmw-cyclonedds-cpp \
    && rm -rf /var/lib/apt/lists/*

# --- HailoRT + libcamera dagli stage di build --------------------------------
COPY --from=hailort-build   /staging/usr/local /usr/local
COPY --from=libcamera-build /staging/usr/local /usr/local
RUN pip install /usr/local/wheels/hailort-*.whl ruff && ldconfig
# binding python di libcamera (installati sotto /usr/local/lib/<triplet>/python3.x/site-packages)
RUN PYSITE=$(dirname "$(find /usr/local/lib -type d -name libcamera -path '*python*' | head -1)") \
 && test -d "${PYSITE}" \
 && echo "${PYSITE}" > "$(python3 -c 'import site;print(site.getsitepackages()[0])')/libcamera-local.pth"

# --- workspace "deps": pacchetti ROS esterni compilati da sorgente ------------
# camera_ros: driver ROS 2 per libcamera (IMX708 / Camera Module 3)
ARG CAMERA_ROS_REF=0.8.1
WORKDIR /opt/deps_ws
RUN git clone --depth 1 --branch ${CAMERA_ROS_REF} https://github.com/christianrauch/camera_ros.git src/camera_ros \
 && apt-get update \
 && rosdep install --from-paths src --ignore-src -y --rosdistro ${ROS_DISTRO} --skip-keys libcamera \
 && rm -rf /var/lib/apt/lists/* \
 && . /opt/ros/${ROS_DISTRO}/setup.sh \
 && colcon build --cmake-args -DCMAKE_BUILD_TYPE=Release \
 && rm -rf build log

# --- stack voce C++ (llama.cpp, whisper.cpp, onnxruntime) -------------------
COPY --from=voice-build /staging/opt /opt
# trovati da find_package() tramite CMAKE_PREFIX_PATH; strumenti CLI nel PATH
ENV CMAKE_PREFIX_PATH=/opt/llama.cpp:/opt/whisper.cpp:/opt/onnxruntime \
    onnxruntime_ROOT=/opt/onnxruntime \
    PATH=/opt/llama.cpp/bin:/opt/whisper.cpp/bin:${PATH}
RUN echo /opt/onnxruntime/lib > /etc/ld.so.conf.d/onnxruntime.conf && ldconfig

# --- teleoperazione: controller PS5 via Bluetooth (joy / game_controller_node, SDL2)
# (layer separato e in fondo per non invalidare la cache dei layer pesanti sopra)
RUN apt-get update && apt-get install -y --no-install-recommends \
        ros-${ROS_DISTRO}-joy \
    && rm -rf /var/lib/apt/lists/*

# --- utente non-root con gli stessi gruppi device dell'host -------------------
# input: /dev/input/event* (controller PS5) è root:input 660 sull'host
RUN set -eux; \
    userdel -r ubuntu 2>/dev/null || true; \
    groupadd -g ${USER_GID} ${USERNAME}; \
    useradd -m -s /bin/bash -u ${USER_UID} -g ${USER_GID} ${USERNAME}; \
    for g in gpio:${HOST_GPIO_GID} i2c:${HOST_I2C_GID} spi:${HOST_SPI_GID} hostrender:${HOST_RENDER_GID} hostinput:${HOST_INPUT_GID}; do \
        name=${g%%:*}; gid=${g##*:}; \
        getent group ${gid} >/dev/null || groupadd -g ${gid} ${name}; \
        usermod -aG $(getent group ${gid} | cut -d: -f1) ${USERNAME}; \
    done; \
    usermod -aG dialout,audio,video,plugdev ${USERNAME}; \
    echo "${USERNAME} ALL=(ALL) NOPASSWD:ALL" > /etc/sudoers.d/${USERNAME}; \
    chmod 0440 /etc/sudoers.d/${USERNAME}; \
    # il volume ccache viene inizializzato da questa cartella: deve essere già dell'utente
    install -d -o ${USERNAME} -g ${USERNAME} /home/${USERNAME}/.ccache

COPY ros_entrypoint.sh /ros_entrypoint.sh
COPY bashrc.d/ /etc/pasqualo/bashrc.d/
# ambiente ROS sia nelle shell interattive (bash.bashrc) sia nelle login (profile.d)
RUN chmod +x /ros_entrypoint.sh \
 && echo 'for f in /etc/pasqualo/bashrc.d/*.sh; do . "$f"; done' >> /etc/bash.bashrc \
 && echo 'for f in /etc/pasqualo/bashrc.d/*.sh; do . "$f"; done' > /etc/profile.d/pasqualo-ros.sh

ENV ROS_DISTRO=${ROS_DISTRO} \
    RMW_IMPLEMENTATION=rmw_cyclonedds_cpp \
    CCACHE_DIR=/home/${USERNAME}/.ccache \
    PULSE_SERVER=unix:/run/user/${USER_UID}/pulse/native

USER ${USERNAME}
WORKDIR /ws
ENTRYPOINT ["/ros_entrypoint.sh"]
CMD ["bash"]

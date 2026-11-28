cmake_minimum_required(VERSION 3.16)
project(pasqualo_voice LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_action REQUIRED)
find_package(std_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(nav2_msgs REQUIRED)

# llama.cpp e whisper.cpp hanno ognuno la propria copia di ggml: usarli in
# eseguibili (nodi) separati, mai nello stesso target.
find_package(llama REQUIRED)     # target: llama
find_package(whisper REQUIRED)   # target: whisper
# ONNX Runtime (wake word, TTS Piper/Kokoro)
find_package(onnxruntime REQUIRED)  # target: onnxruntime::onnxruntime
# audio + fonemizzazione per Piper
find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile)
find_library(ESPEAK_NG_LIB espeak-ng REQUIRED)

# --- nodi: aggiungerli qui -------------------------------------------------
# add_executable(<nodo> src/<nodo>.cpp)
# target_include_directories(<nodo> PRIVATE include)
# target_link_libraries(<nodo> rclcpp::rclcpp ...)
# install(TARGETS <nodo> DESTINATION lib/${PROJECT_NAME})

install(DIRECTORY include/ DESTINATION include)
install(DIRECTORY launch config DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  set(ament_cmake_copyright_FOUND TRUE)
  set(ament_cmake_cpplint_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()

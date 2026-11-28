cmake_minimum_required(VERSION 3.16)
project(pasqualo_hub LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_lifecycle REQUIRED)
find_package(std_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(diagnostic_updater REQUIRED)
find_package(tf2_ros REQUIRED)

# UART: termios (libc). GPIO (pulsante soft-latch): libgpiod C++ (gpiod.hpp, v1.6)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GPIODCXX REQUIRED IMPORTED_TARGET libgpiodcxx)
# uso: target_link_libraries(<nodo> PkgConfig::GPIODCXX)

# --- uart-lib (git submodule, C puro: framing COBS + CRC16 + messaggi) --------
set(UART_LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/uart-lib)
if(NOT EXISTS ${UART_LIB_DIR}/include/frame.h)
  message(FATAL_ERROR "uart-lib mancante: esegui 'git submodule update --init' nella root del repo")
endif()
add_library(uart_lib STATIC
  ${UART_LIB_DIR}/src/frame.c
  ${UART_LIB_DIR}/src/cobs.c
  ${UART_LIB_DIR}/src/crc16.c)
target_include_directories(uart_lib PUBLIC ${UART_LIB_DIR}/include)
set_target_properties(uart_lib PROPERTIES POSITION_INDEPENDENT_CODE ON)

# --- UartLink: seriale termios + framing ---------------------------------------
add_library(uart_link STATIC src/uart_link.cpp)
target_include_directories(uart_link PUBLIC include)
target_link_libraries(uart_link PUBLIC uart_lib)

# --- nodi ----------------------------------------------------------------------
add_executable(hub_node src/hub_node.cpp)
target_link_libraries(hub_node uart_link rclcpp::rclcpp ${sensor_msgs_TARGETS})
install(TARGETS hub_node DESTINATION lib/${PROJECT_NAME})

# altri nodi:
# add_executable(<nodo> src/<nodo>.cpp)
# target_link_libraries(<nodo> rclcpp::rclcpp ...)
# install(TARGETS <nodo> DESTINATION lib/${PROJECT_NAME})

install(DIRECTORY include/ DESTINATION include)
install(DIRECTORY launch config DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  set(ament_cmake_copyright_FOUND TRUE)
  set(ament_cmake_cpplint_FOUND TRUE)
  # i file di uart-lib non seguono lo stile ROS: escludo il submodule dai linter
  # (i linter fanno glob non ricorsivi: servono i pattern per cartella)
  set(AMENT_LINT_AUTO_FILE_EXCLUDE
    ${UART_LIB_DIR}/src/*
    ${UART_LIB_DIR}/include/*)
  ament_lint_auto_find_test_dependencies()

  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_uart_link test/test_uart_link.cpp)
  target_link_libraries(test_uart_link uart_link util)
endif()

ament_package()

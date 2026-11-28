cmake_minimum_required(VERSION 3.16)
project(pasqualo_teleop LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)

add_executable(head_teleop src/head_teleop.cpp)
target_link_libraries(head_teleop rclcpp::rclcpp ${sensor_msgs_TARGETS})
add_executable(head_sweep src/head_sweep.cpp)
target_link_libraries(head_sweep rclcpp::rclcpp ${sensor_msgs_TARGETS})

install(TARGETS head_teleop head_sweep DESTINATION lib/${PROJECT_NAME})

install(DIRECTORY launch config DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  set(ament_cmake_copyright_FOUND TRUE)
  set(ament_cmake_cpplint_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()

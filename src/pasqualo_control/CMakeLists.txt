cmake_minimum_required(VERSION 3.16)
project(pasqualo_control LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(vision_msgs REQUIRED)
find_package(tf2_ros REQUIRED)
find_package(Eigen3 REQUIRED)

# --- nodi: aggiungerli qui -------------------------------------------------
# follower_node: target persona -> velocità desiderata (v, w)
# wheel_controller_node: velocità desiderata + stato ruote -> coppie per l'STM32
#
# add_executable(<nodo> src/<nodo>.cpp)
# target_include_directories(<nodo> PRIVATE include)
# target_link_libraries(<nodo> rclcpp::rclcpp ${geometry_msgs_TARGETS} ...)
# install(TARGETS <nodo> DESTINATION lib/${PROJECT_NAME})

install(DIRECTORY include/ DESTINATION include)
install(DIRECTORY launch config DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  set(ament_cmake_copyright_FOUND TRUE)
  set(ament_cmake_cpplint_FOUND TRUE)
  # formattazione: un solo strumento, clang-format con il .clang-format della root
  # (lo stesso che usa l'editor al salvataggio) al posto di uncrustify
  set(ament_cmake_uncrustify_FOUND TRUE)
  set(ament_cmake_clang_format_CONFIG_FILE ${CMAKE_CURRENT_SOURCE_DIR}/../../.clang-format)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()

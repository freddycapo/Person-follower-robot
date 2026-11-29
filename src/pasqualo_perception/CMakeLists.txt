cmake_minimum_required(VERSION 3.16)
project(pasqualo_perception LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_components REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(vision_msgs REQUIRED)
find_package(cv_bridge REQUIRED)
find_package(image_transport REQUIRED)
find_package(OpenCV REQUIRED)

# HailoRT: deve combaciare con il driver dell'host
find_package(HailoRT 4.20.0 EXACT REQUIRED)
# uso: target_link_libraries(<nodo> HailoRT::libhailort)

# libcamera (fork Raspberry Pi, in /usr/local) se serve accesso diretto alla camera
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBCAMERA REQUIRED IMPORTED_TARGET libcamera)
# uso: target_link_libraries(<nodo> PkgConfig::LIBCAMERA)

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
  # formattazione: un solo strumento, clang-format con il .clang-format della root
  # (lo stesso che usa l'editor al salvataggio) al posto di uncrustify
  set(ament_cmake_uncrustify_FOUND TRUE)
  set(ament_cmake_clang_format_CONFIG_FILE ${CMAKE_CURRENT_SOURCE_DIR}/../../.clang-format)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()

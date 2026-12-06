cmake_minimum_required(VERSION 3.16)
project(pasqualo_hub LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(diagnostic_updater REQUIRED)

# --- uart-lib (git submodule, C puro: framing COBS + CRC16 + messaggi) --------
# Stessa libreria del firmware STM32: i messaggi sono definiti solo in uart-msg.h.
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


add_executable(uart_dump src/uart_dump.cpp)
target_link_libraries(uart_dump uart_lib)
install(TARGETS uart_dump DESTINATION lib/${PROJECT_NAME})

# --- UartLink: seriale termios + framing (trasporto, nessuna logica robot) ----
# da scrivere: quando c'è, scommentare qui e il test in fondo.
# add_library(uart_link STATIC src/uart_link.cpp)
# target_include_directories(uart_link PUBLIC include)
# target_link_libraries(uart_link PUBLIC uart_lib)

# --- nodi ----------------------------------------------------------------------
# hub_node: unico proprietario della UART verso l'STM32 (vedi README).
# add_executable(hub_node src/hub_node.cpp)
# target_link_libraries(hub_node uart_link rclcpp::rclcpp
#   ${sensor_msgs_TARGETS} ${geometry_msgs_TARGETS} diagnostic_updater::diagnostic_updater)
# install(TARGETS hub_node DESTINATION lib/${PROJECT_NAME})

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
  # i file di uart-lib non seguono lo stile ROS: escludo il submodule dai linter
  # (i linter fanno glob non ricorsivi: servono i pattern per cartella)
  set(AMENT_LINT_AUTO_FILE_EXCLUDE
    ${UART_LIB_DIR}/src/*
    ${UART_LIB_DIR}/include/*)
  ament_lint_auto_find_test_dependencies()
  # il controllo automatico di clang-format guarda tutti i file del pacchetto e non rispetta
  # AMENT_LINT_AUTO_FILE_EXCLUDE: lo tolgo e lo chiamo solo sulle nostre cartelle
  list(REMOVE_ITEM AMENT_EXTENSIONS_ament_lint_auto
    "ament_cmake_clang_format:ament_cmake_clang_format_lint_hook.cmake")
  file(GLOB_RECURSE _own_sources
    src/*.c src/*.cpp include/*.h include/*.hpp test/*.c test/*.cpp test/*.hpp)
  if(_own_sources)  # senza file ament_clang_format fallisce con "No files found"
    ament_clang_format(src include test)
  endif()

  # test di UartLink (da scrivere):
  # find_package(ament_cmake_gtest REQUIRED)
  # ament_add_gtest(test_uart_link test/test_uart_link.cpp)
  # target_link_libraries(test_uart_link uart_link util)
endif()

ament_package()

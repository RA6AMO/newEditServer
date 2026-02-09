cmake_minimum_required(VERSION 3.20)

# vcpkg toolchain для minio-cpp
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "/opt/vcpkg/scripts/buildsystems/vcpkg.cmake" CACHE STRING "")
endif()

project(workshop_server LANGUAGES C CXX)

find_package(Drogon REQUIRED)
find_package(miniocpp CONFIG REQUIRED)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

## Явная линковка вместо слепого GLOB по всем .a/.dll.a

# Пути к заголовкам сторонних библиотек
set(THIRD_PARTY_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/libs/include")

file(GLOB_RECURSE PROJECT_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/src/*.cpp"
  "${CMAKE_SOURCE_DIR}/src/TreeWidgets/*.cpp"
  "${CMAKE_SOURCE_DIR}/src/DB/*.cpp"
  "${CMAKE_SOURCE_DIR}/src/Table/*.cpp"
  "${CMAKE_SOURCE_DIR}/src/workers/*.cpp"
  "${CMAKE_SOURCE_DIR}/src/Lan/*.cpp"
  "${CMAKE_SOURCE_DIR}/src/Lan/RowAdd/*.cpp"
  "${CMAKE_SOURCE_DIR}/src/Lan/CellUpdate/*.cpp"
  "${CMAKE_SOURCE_DIR}/src/Lan/RowFind/*.cpp"
)

# Добавляем заголовочные файлы для правильной работы MOC с Q_OBJECT
file(GLOB_RECURSE PROJECT_HEADERS CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/include/*.h"
  "${CMAKE_SOURCE_DIR}/include/TreeWidgets/*.h"
  "${CMAKE_SOURCE_DIR}/include/DB/*.h"
  "${CMAKE_SOURCE_DIR}/include/Table/*.h"
  "${CMAKE_SOURCE_DIR}/include/workers/*.h"
  "${CMAKE_SOURCE_DIR}/include/Lan/*.h"
  "${CMAKE_SOURCE_DIR}/src/Lan/RowAdd/*.h"
)

add_executable(app ${PROJECT_SOURCES} ${PROJECT_HEADERS})

# Используем найденные папки с заголовками
target_include_directories(app PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/TreeWidgets"
    "${CMAKE_SOURCE_DIR}/include/DB"
    "${CMAKE_SOURCE_DIR}/include/Table"
    "${CMAKE_SOURCE_DIR}/include/Storage"
    "${CMAKE_SOURCE_DIR}/include/Lan"
    "${CMAKE_SOURCE_DIR}/include/Loger"
    "${CMAKE_SOURCE_DIR}/src/Lan/RowAdd"
    ${THIRD_PARTY_INCLUDE_DIR}
)

# Drogon (HTTP-фреймворк)
find_package(Drogon REQUIRED)

# Ищем системную библиотеку Argon2
find_library(ARGON2_LIBRARY argon2)
if(NOT ARGON2_LIBRARY)
  message(FATAL_ERROR "libargon2 (Argon2) not found. Установите пакет libargon2-dev.")
endif()

# Ищем библиотеку UUID
find_library(UUID_LIBRARY uuid)
if(NOT UUID_LIBRARY)
  message(WARNING "libuuid not found. UUID generation may not work correctly.")
endif()

# Линкуем библиотеки
target_link_libraries(app PRIVATE
  Drogon::Drogon
  ${ARGON2_LIBRARY}
  miniocpp::miniocpp
)
if(UUID_LIBRARY)
  target_link_libraries(app PRIVATE ${UUID_LIBRARY})
endif()

if(WIN32)
  # Устаревшие системные зависимости нужны только при сборке под Windows
  target_link_libraries(app PRIVATE shell32 advapi32 ole32 uuid winmm ws2_32)
endif()

if(MSVC)
  target_compile_options(app PRIVATE /W4 /permissive-)
else()
  target_compile_options(app PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Устанавливаем путь вывода исполняемого файла в build/bin
set_target_properties(app PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)


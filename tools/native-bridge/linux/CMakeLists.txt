cmake_minimum_required(VERSION 3.22)
project(multistonks LANGUAGES C CXX)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "This target is for native Linux clients.")
endif()
set(MBEDTLS_ROOT "" CACHE PATH "Extracted Mbed TLS 4.1.2 release")
if(NOT EXISTS "${MBEDTLS_ROOT}/tf-psa-crypto/CMakeLists.txt")
  message(FATAL_ERROR "Set MBEDTLS_ROOT to the full Mbed TLS 4.1.2 source directory.")
endif()
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(GEN_FILES OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
add_subdirectory("${MBEDTLS_ROOT}" mbedtls EXCLUDE_FROM_ALL)
find_package(Threads REQUIRED)
find_library(SDL_AUDIO SDL2 REQUIRED)
find_library(X_CLIENT X11 REQUIRED)
find_library(X_RESOURCE XRes REQUIRED)
add_library(multistonks SHARED client.cpp telephone.cpp ../transport/worker/session-worker.cpp
  ../client-character/native-client-cash-grant.cpp
  ../client-character/client-custody-protocol.cpp
  ../src/native-client-permit.cpp ../gameplay/action-json.cpp
  ../gameplay/native-client-world-codec.cpp ../gameplay/company-charts-data.cpp)
target_compile_features(multistonks PRIVATE cxx_std_20)
target_link_libraries(multistonks PRIVATE MbedTLS::mbedtls Threads::Threads
  ${SDL_AUDIO} ${X_CLIENT} ${X_RESOURCE})
set_target_properties(multistonks PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
# Retain the shared grant codec without linking the host-only ledger routines.
set_source_files_properties(../client-character/native-client-cash-grant.cpp
  ../client-character/client-custody-protocol.cpp PROPERTIES COMPILE_OPTIONS "-ffunction-sections")
target_link_options(multistonks PRIVATE -Wl,--gc-sections -Wl,--exclude-libs,ALL -Wl,-z,defs)

# Produce a Linux-only mod without changing how Windows loads its bridge.
set(menu "${CMAKE_CURRENT_SOURCE_DIR}/../../../mods/stonks_multiplayer.meow" CACHE FILEPATH "Shared multiplayer mod")
set(adapter "${CMAKE_CURRENT_SOURCE_DIR}/client.meow")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${menu}" "${adapter}")
file(READ "${menu}" source)
file(READ "${adapter}" linux_client)
if(NOT source MATCHES "-- @NATIVE_LINUX_CLIENT@")
  message(FATAL_ERROR "Linux menu insertion point missing")
endif()
string(REPLACE "-- @NATIVE_LINUX_CLIENT@" "${linux_client}" result "${source}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/stonks_multiplayer.meow" "${result}")
configure_file(MultiStonks.sh MultiStonks.sh @ONLY NEWLINE_STYLE UNIX)
install(TARGETS multistonks LIBRARY DESTINATION .)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/stonks_multiplayer.meow" DESTINATION .)
install(PROGRAMS "${CMAKE_CURRENT_BINARY_DIR}/MultiStonks.sh" DESTINATION .)

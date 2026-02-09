cmake_minimum_required(VERSION 4.0)
project(keep_sync LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
include(GNUInstallDirs)

option(KEEP_SYNC_MINGW_STATIC_RUNTIME "Link GNU runtime statically for MinGW GCC." ON)
# Prefer static third-party libs to reduce runtime DLL dependencies.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  spdlog
  GIT_REPOSITORY https://github.com/gabime/spdlog.git
  GIT_TAG v1.14.1
)
FetchContent_MakeAvailable(spdlog)

FetchContent_Declare(
  inih
  GIT_REPOSITORY https://github.com/benhoyt/inih.git
  GIT_TAG r58
)
FetchContent_MakeAvailable(inih)
add_library(inih_lib STATIC "${inih_SOURCE_DIR}/ini.c")
target_include_directories(inih_lib PUBLIC "${inih_SOURCE_DIR}")
set_target_properties(inih_lib PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)

set(EFSW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(EFSW_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  efsw
  GIT_REPOSITORY https://github.com/SpartanJ/efsw.git
  GIT_TAG 1.4.0
)
FetchContent_MakeAvailable(efsw)

set(EFSW_TARGET "")
if(TARGET efsw::efsw)
  set(EFSW_TARGET efsw::efsw)
elseif(TARGET efsw)
  set(EFSW_TARGET efsw)
endif()
if(EFSW_TARGET STREQUAL "")
  message(FATAL_ERROR "Could not detect efsw target name.")
endif()

find_package(CURL QUIET)
if(NOT CURL_FOUND)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
  set(BUILD_LIBCURL_DOCS OFF CACHE BOOL "" FORCE)
  set(BUILD_MISC_DOCS OFF CACHE BOOL "" FORCE)
  set(ENABLE_ZLIB_COMPRESSION OFF CACHE BOOL "" FORCE)
  if(WIN32)
    set(CRYPTO_BACKEND "WinCNG" CACHE STRING "" FORCE)
  endif()
  FetchContent_Declare(
    libssh2
    GIT_REPOSITORY https://github.com/libssh2/libssh2.git
    GIT_TAG libssh2-1.11.1
  )
  FetchContent_MakeAvailable(libssh2)
  set(LIBSSH2_INCLUDE_DIR "${libssh2_SOURCE_DIR}/include" CACHE PATH "libssh2 include directory" FORCE)
  if(TARGET libssh2)
    set(LIBSSH2_LIBRARY "libssh2" CACHE FILEPATH "libssh2 library target" FORCE)
  elseif(TARGET libssh2::libssh2)
    set(LIBSSH2_LIBRARY "libssh2::libssh2" CACHE FILEPATH "libssh2 library target" FORCE)
  endif()
  set(CURL_USE_LIBPSL OFF CACHE BOOL "" FORCE)
  set(CURL_ZLIB OFF CACHE BOOL "" FORCE)
  set(CURL_BROTLI OFF CACHE BOOL "" FORCE)
  set(CURL_ZSTD OFF CACHE BOOL "" FORCE)
  set(USE_NGHTTP2 OFF CACHE BOOL "" FORCE)
  set(USE_LIBIDN2 OFF CACHE BOOL "" FORCE)
  set(CURL_USE_LIBSSH2 ON CACHE BOOL "" FORCE)
  set(CURL_USE_LIBSSH OFF CACHE BOOL "" FORCE)
  set(CURL_USE_WOLFSSH OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    curl
    GIT_REPOSITORY https://github.com/curl/curl.git
    GIT_TAG curl-8_12_1
  )
  FetchContent_MakeAvailable(curl)
endif()

set(CURL_TARGET "")
if(TARGET CURL::libcurl)
  set(CURL_TARGET CURL::libcurl)
elseif(TARGET libcurl)
  set(CURL_TARGET libcurl)
elseif(TARGET libcurl_static)
  set(CURL_TARGET libcurl_static)
elseif(TARGET libcurl_shared)
  set(CURL_TARGET libcurl_shared)
endif()
if(CURL_TARGET STREQUAL "")
  message(FATAL_ERROR "Could not detect libcurl target name.")
endif()

add_executable(
  keep_sync
  src/main.cpp
  src/core/app.cpp
  src/config/config_types.cpp
  src/config/config_loader.cpp
  src/config/config_validator.cpp
  src/filter/ignore_matcher.cpp
  src/filter/debouncer.cpp
  src/log/logger.cpp
  src/sync/rule_matcher.cpp
  src/sync/task_queue.cpp
  src/sync/sync_engine.cpp
  src/watch/watch_service.cpp
  src/watch/reconciler.cpp
  src/transfer/curl_transfer_client.cpp
)

target_include_directories(keep_sync PRIVATE src "${inih_SOURCE_DIR}")
target_link_libraries(keep_sync PRIVATE ${CURL_TARGET} ${EFSW_TARGET} inih_lib spdlog::spdlog)
if(TARGET libssh2)
  target_link_libraries(keep_sync PRIVATE libssh2)
elseif(TARGET libssh2::libssh2)
  target_link_libraries(keep_sync PRIVATE libssh2::libssh2)
endif()

if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND KEEP_SYNC_MINGW_STATIC_RUNTIME)
  target_link_options(keep_sync PRIVATE -static-libgcc -static-libstdc++ -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic)
endif()

if(WIN32)
  target_link_libraries(keep_sync PRIVATE ws2_32 crypt32 wldap32)
endif()

if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  get_filename_component(MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  set(MINGW_WINPTHREAD_DLL "${MINGW_BIN_DIR}/libwinpthread-1.dll")
  if(EXISTS "${MINGW_WINPTHREAD_DLL}")
    add_custom_command(
      TARGET keep_sync POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              "${MINGW_WINPTHREAD_DLL}" "$<TARGET_FILE_DIR:keep_sync>"
    )
    install(FILES "${MINGW_WINPTHREAD_DLL}" DESTINATION ${CMAKE_INSTALL_BINDIR})
  endif()
endif()

install(TARGETS keep_sync RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES config/keep_sync.ini.example DESTINATION ${CMAKE_INSTALL_BINDIR})

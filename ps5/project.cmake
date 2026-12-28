# Read by OpenRAC's project() (CMAKE_PROJECT_openrac_port_INCLUDE, set in configure.sh). SPDX-License-Identifier: GPL-3.0-or-later
set(PS5_COMPAT "${CMAKE_CURRENT_LIST_DIR}/compat")
function(ps5_finish)
  set_property(SOURCE polaris/backends/vulkan/pipelines/shader_compiler.cpp polaris/backends/vulkan/pipelines/native_shader_compiler.cpp
    APPEND PROPERTY COMPILE_OPTIONS "-include${PS5_COMPAT}/atomic_ref.h")
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL ps5_finish)

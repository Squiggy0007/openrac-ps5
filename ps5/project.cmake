# Read by OpenRAC's project() (CMAKE_PROJECT_openrac_port_INCLUDE, set in configure.sh). SPDX-License-Identifier: GPL-3.0-or-later
set(PS5_COMPAT "${CMAKE_CURRENT_LIST_DIR}/compat")
function(ps5_finish)
  set_property(SOURCE polaris/backends/vulkan/pipelines/shader_compiler.cpp polaris/backends/vulkan/pipelines/native_shader_compiler.cpp
    APPEND PROPERTY COMPILE_OPTIONS "-include${PS5_COMPAT}/atomic_ref.h")
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL ps5_finish)

# The renderer, shared by every game, is built for the console's own processor. The games' code and what they compute with keep
# the PC builds' features (toolchain.cmake). Without contraction the renderer's sums stay those of the PC builds too.
function(ps5_fast_renderer)
  foreach(t openrac_renderer openrac_renderer_graph openrac_renderer_vulkan openrac_renderer_world openrac_renderer_ui openrac_gpu openrac_scene
      openrac_scene_renderer openrac_enhanced_viewer openrac_lighting openrac_materials openrac_fsr3 openrac_fsr3_sdk openrac_render_opt)
    if(TARGET ${t})
      target_compile_options(${t} PRIVATE -O3 -march=znver2 -ffp-contract=off)
    endif()
  endforeach()
endfunction()
cmake_language(DEFER DIRECTORY "${PROJECT_SOURCE_DIR}" CALL ps5_fast_renderer)

# Compiles client/shaders/*.sc with the host's shaderc into C headers for the
# renderers a platform uses. All profiles write the same array names, so
# renderer.cpp never needs to know which one it got.
function(mf_compile_shaders OUT_VAR OUT_DIR PLATFORM)
  find_program(MF_SHADERC NAMES shaderc shaderc.exe PATHS ${TP}/tools/bgfx.cmake/bin NO_DEFAULT_PATH REQUIRED)
  if(PLATFORM STREQUAL "web")
    set(flags --platform asm.js -p 300_es)
  elseif(PLATFORM STREQUAL "linux")
    set(flags --platform linux -p 300_es)
  elseif(PLATFORM STREQUAL "macos")
    set(flags --platform osx -p metal)
  else()
    set(flags --platform windows -p s_5_0 -O 3)
  endif()
  set(dir ${CMAKE_CURRENT_SOURCE_DIR}/client/shaders)
  file(GLOB sources ${dir}/vs_*.sc ${dir}/fs_*.sc)
  set(outs "")
  foreach(s IN LISTS sources)
    get_filename_component(name ${s} NAME_WE)
    string(SUBSTRING ${name} 0 1 kind)
    set(type fragment)
    if(kind STREQUAL "v")
      set(type vertex)
    endif()
    set(out ${OUT_DIR}/${name}.h)
    add_custom_command(OUTPUT ${out}
      COMMAND ${MF_SHADERC} -f ${s} -o ${out} --type ${type} ${flags} --bin2c ${name}
        --varyingdef ${dir}/varying.def.sc -i ${TP}/bgfx.cmake/bgfx/src -i ${dir}
      DEPENDS ${s} ${dir}/varying.def.sc ${dir}/common.sh VERBATIM)
    list(APPEND outs ${out})
  endforeach()
  set(${OUT_VAR} ${outs} PARENT_SCOPE)
endfunction()

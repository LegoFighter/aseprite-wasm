# Aseprite Code Generator
# Copyright (C) 2014-2017  David Capello

add_executable(gen
  check_strings.cpp
  gen.cpp
  pref_types.cpp
  strings_class.cpp
  theme_class.cpp
  ui_class.cpp)

if(MSVC)
  # Fix problem compiling gen from a Visual Studio solution
  set_target_properties(gen
    PROPERTIES LINK_FLAGS -ENTRY:"mainCRTStartup")
endif()

target_link_libraries(gen
  laf-base
  cfg-lib
  ${TINYXML_LIBRARY})

if(EMSCRIPTEN)
  # Run the code generator directly on the host filesystem via Node.js during
  # Emscripten cross-compilation (avoids requiring a separate native host build
  # when -DGEN_EXE is not passed).
  target_compile_options(gen PRIVATE "-fexceptions")
  target_link_options(gen PRIVATE
    "-fexceptions"
    "-sNODERAWFS=1"
    "-sENVIRONMENT=node"
    "-sALLOW_MEMORY_GROWTH=1")
  set_target_properties(gen PROPERTIES SUFFIX ".js")
endif()

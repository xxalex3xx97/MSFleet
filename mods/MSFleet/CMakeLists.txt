set(TARGET MSFleet)

add_library(${TARGET} SHARED
    dllmain.cpp
)

target_include_directories(${TARGET} PRIVATE .)
target_link_libraries(${TARGET} PUBLIC UE4SS)
if (MSVC)
  target_compile_options(${TARGET} PRIVATE /bigobj)
endif()

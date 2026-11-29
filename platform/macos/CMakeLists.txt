add_library(eq_platform STATIC backend.cpp)
set_target_properties(eq_platform PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_compile_options(eq_platform PRIVATE -fblocks)
target_include_directories(eq_platform PRIVATE
    "${PROJECT_SOURCE_DIR}/libs/transport" "${PROJECT_SOURCE_DIR}/drivers/macos-hal")
target_link_libraries(eq_platform PRIVATE "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreFoundation")
add_dependencies(eq_platform yogieq-hal yogieq-broker)


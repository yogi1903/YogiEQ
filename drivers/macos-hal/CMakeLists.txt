add_library(yogieq-hal MODULE driver.cpp)
set_target_properties(yogieq-hal PROPERTIES PREFIX "" AUTOMOC OFF AUTOUIC OFF)
target_compile_options(yogieq-hal PRIVATE -fblocks)
target_link_libraries(yogieq-hal PRIVATE "-framework CoreFoundation" "-framework CoreAudio")
# Keep the driver and broker together under all CMake generators.
set(driver_bundle "$<TARGET_FILE_DIR:yogieq-hal>/YogiEQ.driver/Contents")
add_custom_command(TARGET yogieq-hal POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${driver_bundle}/MacOS"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:yogieq-hal>" "${driver_bundle}/MacOS/YogiEQ"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist" "${driver_bundle}/Info.plist"
    VERBATIM)
set_property(TARGET yogieq-hal APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist")

add_executable(yogieq-broker broker.cpp)
set_target_properties(yogieq-broker PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_compile_options(yogieq-broker PRIVATE -fblocks)
target_link_libraries(yogieq-broker PRIVATE "-framework CoreFoundation" "-framework SystemConfiguration")

if(BUILD_TESTING)
    add_executable(macos_ring_test ring_test.cpp)
    set_target_properties(macos_ring_test PROPERTIES AUTOMOC OFF AUTOUIC OFF)
    target_compile_options(macos_ring_test PRIVATE -UNDEBUG)
    add_test(NAME macos_transport_ring COMMAND macos_ring_test)
endif()


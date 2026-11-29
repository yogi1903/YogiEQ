find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
set(desktop_dir "${PROJECT_SOURCE_DIR}/apps/desktop")
add_executable(desktop_qml_test
    desktop_qml_test.cpp
    "${desktop_dir}/studio.cpp"
    "${desktop_dir}/commands.cpp"
    "${desktop_dir}/response.cpp"
    "${desktop_dir}/studio.hpp"
)
target_compile_definitions(desktop_qml_test PRIVATE YOGIEQ_QML_PATH="${desktop_dir}/qml/Main.qml")
target_include_directories(desktop_qml_test PRIVATE "${desktop_dir}")
target_link_libraries(desktop_qml_test PRIVATE eq_control eq_library Qt6::Test Qt6::Quick
    Qt6::QuickControls2 Qt6::Network Qt6::Concurrent)
if(TARGET eq_keys)
    target_link_libraries(desktop_qml_test PRIVATE eq_keys)
endif()
add_test(NAME desktop_qml_gestures COMMAND desktop_qml_test)
set_tests_properties(desktop_qml_gestures PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic")

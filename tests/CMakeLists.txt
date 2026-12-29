qt_add_executable(aha_core_tests engine_config_test.cpp)
target_link_libraries(aha_core_tests PRIVATE aha_core Qt6::Test aha_options)
add_test(NAME engine_config COMMAND aha_core_tests)

qt_add_executable(aha_network_tests engine_client_test.cpp)
target_link_libraries(aha_network_tests PRIVATE aha_network Qt6::Test aha_options)
add_test(NAME engine_client COMMAND aha_network_tests)

add_test(NAME app_startup COMMAND aha-flow --smoke-test)
set_tests_properties(app_startup PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 10)
set_tests_properties(engine_config engine_client PROPERTIES TIMEOUT 20)

qt_add_executable(aha_behavior_tests behavior_test.cpp)
target_link_libraries(aha_behavior_tests PRIVATE aha_network aha_audio Qt6::Test aha_options)
target_compile_definitions(aha_behavior_tests PRIVATE AHA_FLOW_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME behavior COMMAND aha_behavior_tests)

qt_add_executable(aha_cache_tests cache_test.cpp)
target_link_libraries(aha_cache_tests PRIVATE aha_storage FLAC Qt6::Test aha_options)
add_test(NAME audio_cache COMMAND aha_cache_tests)

qt_add_executable(aha_session_tests session_test.cpp)
target_link_libraries(aha_session_tests PRIVATE aha_session Qt6::Test aha_options)
add_test(NAME session_lifecycle COMMAND aha_session_tests)

qt_add_executable(aha_ui_tests ui_test.cpp)
target_link_libraries(aha_ui_tests PRIVATE aha_ui Qt6::Test aha_options)
add_test(NAME ui_behavior COMMAND aha_ui_tests)
set_tests_properties(ui_behavior PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
set_tests_properties(behavior audio_cache session_lifecycle PROPERTIES TIMEOUT 30)

qt_add_executable(aha_correction_tests correction_test.cpp)
target_link_libraries(aha_correction_tests PRIVATE aha_network Qt6::Test aha_options)
add_test(NAME text_correction COMMAND aha_correction_tests)
set_tests_properties(text_correction PROPERTIES TIMEOUT 30)

if(AHA_PORTABLE_LINUX)
    qt_add_executable(aha_runtime_probe runtime_probe.cpp)
    target_link_libraries(aha_runtime_probe PRIVATE Qt6::Network Qt6::Multimedia aha_options)
endif()

if(TARGET aha-flow-launcher)
    qt_add_executable(aha_launcher_tests launcher_test.cpp)
    target_link_libraries(aha_launcher_tests PRIVATE Qt6::Core Qt6::Test aha_options)
    target_compile_definitions(aha_launcher_tests PRIVATE AHA_LAUNCHER_PATH="$<TARGET_FILE:aha-flow-launcher>")
    add_dependencies(aha_launcher_tests aha-flow-launcher)
    add_test(NAME portable_launcher COMMAND aha_launcher_tests)
    set_tests_properties(portable_launcher PROPERTIES TIMEOUT 20)
endif()

qt_add_executable(aha_realtime_tests realtime_test.cpp)
target_link_libraries(aha_realtime_tests PRIVATE aha_network Qt6::Test aha_options)
add_test(NAME realtime_configuration COMMAND aha_realtime_tests)
set_tests_properties(realtime_configuration PROPERTIES TIMEOUT 30)

qt_add_executable(aha_tray_tests tray_test.cpp)
target_link_libraries(aha_tray_tests PRIVATE aha_ui Qt6::Test aha_options)
add_test(NAME tray_lifecycle COMMAND aha_tray_tests)
set_tests_properties(tray_lifecycle PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)

# Real Linux SNI registration on an isolated bus/display, without a desktop shell.
if(UNIX AND NOT APPLE)
    find_package(Qt6 QUIET COMPONENTS DBus)
    find_program(AHA_DBUS_RUN_SESSION dbus-run-session)
    find_program(AHA_XVFB_RUN xvfb-run)
    if(TARGET Qt6::DBus AND AHA_DBUS_RUN_SESSION AND AHA_XVFB_RUN)
        qt_add_executable(aha_tray_integration_tests tray_integration_test.cpp)
        target_link_libraries(aha_tray_integration_tests PRIVATE aha_ui Qt6::DBus Qt6::Test aha_options)
        target_compile_definitions(aha_tray_integration_tests PRIVATE AHA_FLOW_EXECUTABLE="$<TARGET_FILE:aha-flow>")
        add_dependencies(aha_tray_integration_tests aha-flow)
        # Test-only dependency for the clean container; do not add QtTest to the user package.
        add_custom_command(TARGET aha_tray_integration_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:aha_tray_integration_tests>/tray-runtime
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Test>
                $<TARGET_FILE_DIR:aha_tray_integration_tests>/tray-runtime/libQt6Test.so.6)
        add_test(NAME tray_desktop_integration COMMAND ${AHA_DBUS_RUN_SESSION} -- ${AHA_XVFB_RUN} -a
            ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=xcb $<TARGET_FILE:aha_tray_integration_tests>)
        set_tests_properties(tray_desktop_integration PROPERTIES TIMEOUT 20)
    endif()
endif()

qt_add_executable(aha_vad_tests vad_test.cpp)
target_link_libraries(aha_vad_tests PRIVATE aha_core Qt6::Test aha_options)
add_test(NAME firered_vad COMMAND aha_vad_tests)

qt_add_executable(aha_adapter_tests adapter_test.cpp)
target_link_libraries(aha_adapter_tests PRIVATE aha_network Qt6::Test aha_options)
add_test(NAME transcription_adapters COMMAND aha_adapter_tests)
set_tests_properties(transcription_adapters PROPERTIES TIMEOUT 25)

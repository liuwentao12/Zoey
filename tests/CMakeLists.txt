add_executable(tst_appcontroller tst_appcontroller.cpp)
target_link_libraries(tst_appcontroller PRIVATE zoey_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME appcontroller COMMAND tst_appcontroller)

add_executable(tst_mainwindow
    tst_mainwindow.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/mainwindow.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/mainwindow.h
)
target_link_libraries(tst_mainwindow PRIVATE
    zoey_core
    zoey_devices zoey_ai
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Test
)
add_test(NAME mainwindow COMMAND tst_mainwindow)
set_tests_properties(mainwindow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_telemetry tst_telemetry.cpp)
target_link_libraries(tst_telemetry PRIVATE zoey_core)
add_test(NAME telemetry COMMAND tst_telemetry)

add_executable(tst_lamp tst_lamp.cpp)
target_link_libraries(tst_lamp PRIVATE zoey_devices Qt${QT_VERSION_MAJOR}::Test)
if(DEFINED ENV{ZOEY_INTEGRATION})
    add_test(NAME lamp_roundtrip COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_lamp>)
    set_tests_properties(lamp_roundtrip PROPERTIES ENVIRONMENT "ZOEY_FAULT_TEST=1" TIMEOUT 30)
endif()
if(DEFINED ENV{ZOEY_INTEGRATION})
    add_test(NAME lamp_ui COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_mainwindow> lampChat)
    set_tests_properties(lamp_ui PROPERTIES ENVIRONMENT "ZOEY_UI_LAMP_TEST=1;QT_QPA_PLATFORM=offscreen" TIMEOUT 35)
endif()

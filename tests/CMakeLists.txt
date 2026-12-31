add_test(NAME demo_dependencies COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_demo_dependencies.sh)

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

add_executable(tst_device tst_device.cpp)
target_link_libraries(tst_device PRIVATE zoey_devices Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME directory_persistence COMMAND tst_device directoryPersistence)
add_test(NAME device_id COMMAND tst_device validId)
if(DEFINED ENV{ZOEY_INTEGRATION})
    add_test(NAME discovery_ui COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_mainwindow> discovery)
    set_tests_properties(discovery_ui PROPERTIES ENVIRONMENT "ZOEY_DISCOVERY_TEST=1;ZOEY_DEVICE_IDS=alpha;ZOEY_VIRTUAL_IDS=alpha,beta;ZOEY_VIRTUAL_CAPS=state;QT_QPA_PLATFORM=offscreen" TIMEOUT 35)

    add_test(NAME device_roundtrip COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_device>)
    set_tests_properties(device_roundtrip PROPERTIES ENVIRONMENT "ZOEY_FAULT_TEST=1;ZOEY_DEVICE_ID=test_42" TIMEOUT 30)

    add_test(NAME device_ui COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_mainwindow> deviceChat)
    set_tests_properties(device_ui PROPERTIES ENVIRONMENT "ZOEY_UI_DEVICE_TEST=1;QT_QPA_PLATFORM=offscreen" TIMEOUT 35)

    add_test(NAME multi_device_ui COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_mainwindow> multiDeviceChat)
    set_tests_properties(multi_device_ui PROPERTIES ENVIRONMENT "ZOEY_MULTI_TEST=1;ZOEY_DEVICE_IDS=alpha,beta;QT_QPA_PLATFORM=offscreen" TIMEOUT 35)
endif()

add_executable(tst_tools tst_tools.cpp)
target_link_libraries(tst_tools PRIVATE zoey_devices zoey_ai Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME tool_schema COMMAND tst_tools schema)
set_tests_properties(tool_schema PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(DEFINED ENV{ZOEY_INTEGRATION})
    add_test(NAME tool_roundtrip COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_tools> integration)
    set_tests_properties(tool_roundtrip PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;ZOEY_DEVICE_ID=alpha;ZOEY_DEVICE_IDS=alpha" TIMEOUT 45)
endif()

add_executable(tst_models tst_models.cpp)
target_link_libraries(tst_models PRIVATE zoey_ai Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME models COMMAND tst_models)

add_executable(tst_automation tst_automation.cpp)
target_link_libraries(tst_automation PRIVATE zoey_devices Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME automation_guards COMMAND tst_automation guards fanoutGuards)
if(DEFINED ENV{ZOEY_INTEGRATION})
    add_test(NAME automation_compound COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_automation> compoundLinked)
    set_tests_properties(automation_compound PROPERTIES ENVIRONMENT "ZOEY_VIRTUAL_IDS=alpha,beta,gamma" TIMEOUT 40)
    add_test(NAME automation_fanout COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_automation> fanoutLinked)
    set_tests_properties(automation_fanout PROPERTIES ENVIRONMENT "ZOEY_VIRTUAL_IDS=alpha,beta,gamma" TIMEOUT 40)
    add_test(NAME automation_link COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_automation> linked)
    set_tests_properties(automation_link PROPERTIES ENVIRONMENT "ZOEY_VIRTUAL_IDS=alpha,beta" TIMEOUT 40)
endif()

if(DEFINED ENV{ZOEY_INTEGRATION})
    add_test(NAME enroll_device COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_mainwindow> acceptDiscovered)
    set_tests_properties(enroll_device PROPERTIES ENVIRONMENT "ZOEY_ENROLL_TEST=1;ZOEY_VIRTUAL_IDS=fixture;QT_QPA_PLATFORM=offscreen" TIMEOUT 35)
endif()

add_executable(tst_ruletools tst_ruletools.cpp)
target_link_libraries(tst_ruletools PRIVATE zoey_core zoey_devices zoey_ai Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME rule_tool_schema COMMAND tst_ruletools schema fanoutSchema compoundSchema boundedDialog cancelledRequest)
set_tests_properties(rule_tool_schema PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(DEFINED ENV{ZOEY_INTEGRATION})
    add_test(NAME rule_tool_roundtrip COMMAND bash ${PROJECT_SOURCE_DIR}/tools/virtual.sh $<TARGET_FILE:tst_ruletools> integration)
    set_tests_properties(rule_tool_roundtrip PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;ZOEY_VIRTUAL_IDS=alpha,beta,gamma" TIMEOUT 45)
endif()

add_executable(tst_voice tst_voice.cpp)
target_link_libraries(tst_voice PRIVATE zoey_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME voice_local_pipeline COMMAND tst_voice)

add_executable(tst_insights tst_insights.cpp)
target_link_libraries(tst_insights PRIVATE zoey_core zoey_ai Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME proactive_insights COMMAND tst_insights)
set_tests_properties(proactive_insights PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_toolcheck tst_toolcheck.cpp)
target_link_libraries(tst_toolcheck PRIVATE zoey_ai Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME model_tool_check COMMAND tst_toolcheck)
set_tests_properties(model_tool_check PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

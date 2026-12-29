add_subdirectory(ai)
add_subdirectory(core)

add_executable(Zoey
    main.cpp
    ui/mainwindow.cpp
    ui/mainwindow.h
)

target_include_directories(Zoey PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(Zoey PRIVATE
    zoey_core
    zoey_ai
    Qt${QT_VERSION_MAJOR}::Widgets
)

install(TARGETS Zoey RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

find_package(PkgConfig REQUIRED)
pkg_check_modules(MOSQUITTO REQUIRED IMPORTED_TARGET libmosquitto)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Sql)
add_library(zoey_devices STATIC devices/directory.cpp devices/directory.h devices/device.cpp devices/device.h mqtt/transport.cpp mqtt/transport.h)
target_include_directories(zoey_devices PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(zoey_devices PUBLIC Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Sql PRIVATE PkgConfig::MOSQUITTO)
target_link_libraries(Zoey PRIVATE zoey_devices)

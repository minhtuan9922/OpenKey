find_package(PkgConfig REQUIRED)
# 1.5.27: focus_in_id names the client; 1.5.29 is Ubuntu 24.04.
pkg_check_modules(OPENKEY_IBUS REQUIRED IMPORTED_TARGET ibus-1.0>=1.5.27 gio-unix-2.0>=2.66)
include(GNUInstallDirs)

add_executable(ibus-engine-openkey main.cpp Application.cpp Controller.cpp)
target_include_directories(ibus-engine-openkey PRIVATE ../fcitx5)
target_link_libraries(ibus-engine-openkey PRIVATE openkey_engine PkgConfig::OPENKEY_IBUS)
# -Wpedantic rejects the GObject macros.
target_compile_options(ibus-engine-openkey PRIVATE -Wall -Wextra)
if(OPENKEY_WARNINGS_AS_ERRORS)
    target_compile_options(ibus-engine-openkey PRIVATE -Werror)
endif()

set(OPENKEY_IBUS_ENGINE "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ibus-engine-openkey")
configure_file(openkey.xml.in openkey.xml @ONLY)
install(TARGETS ibus-engine-openkey RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR} COMPONENT openkey_ibus)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/openkey.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/ibus/component COMPONENT openkey_ibus)

if(OPENKEY_BUILD_SMOKE_TESTS)
    find_program(OPENKEY_IBUS_BASH bash REQUIRED)
    find_program(OPENKEY_IBUS_DAEMON ibus-daemon REQUIRED)
    find_program(OPENKEY_IBUS_DBUS_RUN_SESSION dbus-run-session REQUIRED)
    add_executable(openkey_ibus_engine_tests ${PROJECT_SOURCE_DIR}/Tests/LinuxIbusEngineTests.cpp)
    target_link_libraries(openkey_ibus_engine_tests PRIVATE PkgConfig::OPENKEY_IBUS)
    target_compile_options(openkey_ibus_engine_tests PRIVATE -Wall -Wextra -Werror)
    add_test(NAME openkey_ibus_engine_tests COMMAND "${OPENKEY_IBUS_BASH}" "${PROJECT_SOURCE_DIR}/Tests/RunIbusTests.sh"
        $<TARGET_FILE:ibus-engine-openkey> $<TARGET_FILE:openkey_ibus_engine_tests>)
    set_tests_properties(openkey_ibus_engine_tests PROPERTIES TIMEOUT 90)
    find_program(OPENKEY_GNOME_NODE node)
    if(OPENKEY_GNOME_NODE)
        add_test(NAME openkey_gnome_extension_tests COMMAND "${OPENKEY_GNOME_NODE}"
            "${PROJECT_SOURCE_DIR}/Tests/LinuxGnomeExtensionTests.mjs")
        set_tests_properties(openkey_gnome_extension_tests PROPERTIES TIMEOUT 20)
    endif()
endif()

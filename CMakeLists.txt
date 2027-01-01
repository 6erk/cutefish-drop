cmake_minimum_required(VERSION 3.16)

project(cutefish-drop VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GNUInstallDirs)

find_package(CutefishToolkit REQUIRED)
find_package(Threads REQUIRED)

# --- Protocol engine (Rust static library) ---------------------------------
set(DROP_ENGINE_CRATE ${PROJECT_SOURCE_DIR}/packages/drop-engine)
set(DROP_ENGINE_LIB ${PROJECT_SOURCE_DIR}/target/release/libdrop_engine.a)
file(GLOB_RECURSE DROP_CORE_SOURCES CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/packages/core/src/*.rs
    ${PROJECT_SOURCE_DIR}/packages/core/Cargo.toml)
find_program(CARGO_EXECUTABLE cargo HINTS "$ENV{HOME}/.cargo/bin" /usr/bin /usr/local/bin)
if(CARGO_EXECUTABLE)
    add_custom_command(
        OUTPUT ${DROP_ENGINE_LIB}
        COMMAND ${CARGO_EXECUTABLE} build -p drop-engine --release
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        DEPENDS ${DROP_ENGINE_CRATE}/src/lib.rs ${DROP_ENGINE_CRATE}/Cargo.toml ${PROJECT_SOURCE_DIR}/Cargo.toml
                ${DROP_CORE_SOURCES}
        COMMENT "Building the Drop protocol engine"
        VERBATIM)
    add_custom_target(drop-engine-build DEPENDS ${DROP_ENGINE_LIB})
elseif(NOT EXISTS ${DROP_ENGINE_LIB})
    message(FATAL_ERROR "cargo is required to build packages/drop-engine (libdrop_engine.a not found)")
else()
    add_custom_target(drop-engine-build)
endif()

# --- Embedded English translations ------------------------------------------
file(READ ${PROJECT_SOURCE_DIR}/data/i18n/en.json DROP_EN_JSON)
configure_file(${PROJECT_SOURCE_DIR}/src/embedded_en.h.in ${CMAKE_CURRENT_BINARY_DIR}/embedded_en.h @ONLY)

# --- Drop application ---------------------------------------------------------
add_executable(cutefish-drop
    src/main.cpp
    src/model.cpp
    src/i18n.cpp
    src/settings.cpp
    src/engine.cpp
    src/notifications.cpp
    src/icons.cpp
    src/dialogs.cpp
    src/qr.cpp
    src/drop_app.cpp
    src/root_view.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/embedded_en.h
)

add_dependencies(cutefish-drop drop-engine-build)

target_include_directories(cutefish-drop PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(cutefish-drop PRIVATE
    DROP_SOURCE_DATA_DIR="${PROJECT_SOURCE_DIR}/data"
    DROP_VERSION="${PROJECT_VERSION}"
)
target_link_libraries(cutefish-drop PRIVATE
    Cutefish::Toolkit
    Threads::Threads
    ${DROP_ENGINE_LIB}
    dl
    m
    rt
)

install(TARGETS cutefish-drop RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY data/i18n DESTINATION ${CMAKE_INSTALL_DATADIR}/cutefish-drop)
install(DIRECTORY data/icons DESTINATION ${CMAKE_INSTALL_DATADIR}/cutefish-drop)
install(FILES data/icons/cutefish-drop.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps)
install(FILES data/icons/cutefish-drop-256.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
install(FILES data/cutefish-drop.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
configure_file(data/org.cutefish.Drop.service.in ${CMAKE_CURRENT_BINARY_DIR}/org.cutefish.Drop.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.cutefish.Drop.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)

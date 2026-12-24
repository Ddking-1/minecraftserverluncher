cmake_minimum_required(VERSION 3.16)
project(MinecraftLauncher)

if(WIN32)
    # Needed for resources/barelauncher.rc (executable icon + version info).
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Every UI string in this project is UTF-8 Hungarian. Without this MSVC reads
# the sources with the machine's ANSI codepage, so the player would see garbled
# text instead of a readable error message.
if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Widgets Test)

find_package(LibFuzzer QUIET)

enable_testing()

add_executable(test_hwid tests/test_hwid.cpp core/HWIDExtractor.cpp)
target_include_directories(test_hwid PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(WIN32)
    target_link_libraries(test_hwid PRIVATE bcrypt iphlpapi)
endif()
add_test(NAME hwid COMMAND test_hwid)

add_executable(test_settings tests/test_settings.cpp core/InstancePersistence.cpp)
target_include_directories(test_settings PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_settings PRIVATE Qt6::Core Qt6::Test)
add_test(NAME settings COMMAND test_settings)

add_executable(test_update_manifest tests/test_update_manifest.cpp updates/UpdateManifest.cpp)
target_include_directories(test_update_manifest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_update_manifest PRIVATE Qt6::Core Qt6::Test)
add_test(NAME update_manifest COMMAND test_update_manifest)

add_executable(test_skin_model tests/test_skin_model.cpp core/SkinModel.cpp)
target_include_directories(test_skin_model PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_skin_model PRIVATE Qt6::Core Qt6::Test)
add_test(NAME skin_model COMMAND test_skin_model)

add_executable(test_backend_contract
    tests/test_backend_contract.cpp
    auth/BackendAuthClient.cpp
    core/HWIDExtractor.cpp
)
target_include_directories(test_backend_contract PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_backend_contract PRIVATE Qt6::Core Qt6::Network Qt6::Test)
if(WIN32)
    target_link_libraries(test_backend_contract PRIVATE bcrypt iphlpapi)
endif()
add_test(NAME backend_contract COMMAND test_backend_contract)

add_executable(test_settings_store tests/test_settings_store.cpp core/SettingsStore.cpp)
target_include_directories(test_settings_store PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_settings_store PRIVATE Qt6::Core Qt6::Test)
add_test(NAME settings_store COMMAND test_settings_store)

add_executable(test_mod_scanner tests/test_mod_scanner.cpp minecraft/ModScanner.cpp)
target_include_directories(test_mod_scanner PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_mod_scanner PRIVATE Qt6::Core Qt6::Test)
add_test(NAME mod_scanner COMMAND test_mod_scanner)

# Instance creation and launch-manifest composition: pure metadata and file
# logic, no network. The fixtures are the Mojang/Fabric JSON shapes.
add_executable(test_instance_provisioning tests/test_instance_provisioning.cpp)
target_include_directories(test_instance_provisioning PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_instance_provisioning PRIVATE
    launcher_minecraft launcher_core Qt6::Core Qt6::Test)
add_test(NAME instance_provisioning COMMAND test_instance_provisioning)

# Adoptium-backed per-instance Java runtime: metadata selection, checksum
# verification, archive extraction and the provisioning record.
add_executable(test_java_provisioning
    tests/test_java_provisioning.cpp
    launch/java/JavaProvisioner.cpp
    launch/java/JavaVersion.cpp
    launch/PathGuards.cpp
)
target_include_directories(test_java_provisioning PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_java_provisioning PRIVATE
    Qt6::Core Qt6::CorePrivate Qt6::Network Qt6::Test)
add_test(NAME java_provisioning COMMAND test_java_provisioning)

# Instance content sync: manifest validation, download, update and obsolete file
# removal against a loopback HTTP server.
add_executable(test_instance_content_sync tests/test_instance_content_sync.cpp)
target_include_directories(test_instance_content_sync PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_instance_content_sync PRIVATE
    launcher_minecraft Qt6::Core Qt6::Network Qt6::Test)
add_test(NAME instance_content_sync COMMAND test_instance_content_sync)
if(MSVC)
    target_compile_options(test_instance_content_sync PRIVATE /W4 /WX)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "(GNU|Clang)")
    target_compile_options(test_instance_content_sync PRIVATE -Wall -Wextra -Werror)
endif()

add_executable(test_skin_cache tests/test_skin_cache.cpp core/SkinCache.cpp core/SkinModel.cpp)
target_include_directories(test_skin_cache PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_skin_cache PRIVATE Qt6::Core Qt6::Test)
add_test(NAME skin_cache COMMAND test_skin_cache)

# The local five-slot skin shelf: validation, dedupe, rotation and the atomic
# index. Core-only and network-free by design.
add_executable(test_skin_slots tests/test_skin_slots.cpp core/SkinSlotStore.cpp)
target_include_directories(test_skin_slots PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_skin_slots PRIVATE Qt6::Core Qt6::Test)
add_test(NAME skin_slots COMMAND test_skin_slots)

add_executable(test_rotating_logger tests/test_rotating_logger.cpp core/RotatingFileLogger.cpp)
target_include_directories(test_rotating_logger PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_rotating_logger PRIVATE Qt6::Core Qt6::Test)
add_test(NAME rotating_logger COMMAND test_rotating_logger)

add_executable(test_update_checker tests/test_update_checker.cpp updates/UpdateChecker.cpp)
target_include_directories(test_update_checker PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_update_checker PRIVATE Qt6::Core Qt6::Test)
add_test(NAME update_checker COMMAND test_update_checker)

add_executable(test_file_integrity tests/test_file_integrity.cpp core/FileIntegrity.cpp)
target_include_directories(test_file_integrity PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_file_integrity PRIVATE Qt6::Core Qt6::Test)
add_test(NAME file_integrity COMMAND test_file_integrity)

add_executable(test_editor_config tests/test_editor_config.cpp core/EditorConfig.cpp core/InstancePersistence.cpp)
target_include_directories(test_editor_config PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_editor_config PRIVATE Qt6::Core)
add_test(NAME editor_config COMMAND test_editor_config)

add_executable(test_skin_client
    tests/test_skin_client.cpp
    core/SkinClient.cpp
    auth/BackendAuthClient.cpp
    core/HWIDExtractor.cpp
)
target_include_directories(test_skin_client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_skin_client PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Test
)
if(WIN32)
    target_link_libraries(test_skin_client PRIVATE bcrypt iphlpapi)
endif()

target_compile_features(test_skin_client PRIVATE cxx_std_17)

add_test(NAME skin_client COMMAND $<TARGET_FILE:test_skin_client>)

# Minecraft Server List Ping client for the right-rail server status: packet
# encoding/decoding and a real local SLP server, no external network.
add_executable(test_server_status
    tests/test_server_status.cpp
    core/ServerStatus.cpp
    core/ServerStatus.h
)
target_include_directories(test_server_status PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_server_status PRIVATE Qt6::Core Qt6::Network Qt6::Test)
if(MSVC)
    target_compile_options(test_server_status PRIVATE /W4 /WX)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "(GNU|Clang)")
    target_compile_options(test_server_status PRIVATE -Wall -Wextra -Werror)
endif()
add_test(NAME server_status COMMAND test_server_status)

add_executable(test_download_asset tests/test_download_asset.cpp core/DownloadAsset.cpp core/FileIntegrity.cpp core/FriendlyError.cpp)
target_include_directories(test_download_asset PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_download_asset PRIVATE Qt6::Core Qt6::Network)
add_test(NAME download_asset COMMAND test_download_asset)

add_executable(test_download_queue tests/test_download_queue.cpp core/DownloadQueue.cpp core/DownloadAsset.cpp core/FileIntegrity.cpp core/FriendlyError.cpp)
target_include_directories(test_download_queue PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_download_queue PRIVATE Qt6::Core Qt6::Network)
add_test(NAME download_queue COMMAND test_download_queue)

add_executable(test_java_detector tests/test_java_detector.cpp game/JavaDetector.cpp)
target_include_directories(test_java_detector PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_java_detector PRIVATE Qt6::Core)
add_test(NAME java_detector COMMAND test_java_detector)

add_executable(test_game_paths tests/test_game_paths.cpp core/GamePaths.cpp)
target_include_directories(test_game_paths PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_game_paths PRIVATE Qt6::Core)
add_test(NAME game_paths COMMAND test_game_paths)

add_executable(test_join_ticket_handoff tests/test_join_ticket_handoff.cpp core/JoinTicketHandoff.cpp)
target_include_directories(test_join_ticket_handoff PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_join_ticket_handoff PRIVATE Qt6::Core Qt6::Test)
add_test(NAME join_ticket_handoff COMMAND test_join_ticket_handoff)

add_executable(test_game_launcher tests/test_game_launcher.cpp core/GameLauncher.cpp game/JavaDetector.cpp)
target_sources(test_game_launcher PRIVATE core/FriendlyError.cpp)
target_include_directories(test_game_launcher PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_game_launcher PRIVATE Qt6::Core)
add_test(NAME game_launcher COMMAND test_game_launcher)

add_executable(test_editor_settings_widget tests/test_editor_settings_widget.cpp gui/EditorSettingsWidget.cpp core/EditorConfig.cpp core/InstancePersistence.cpp)
target_include_directories(test_editor_settings_widget PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_editor_settings_widget PRIVATE Qt6::Widgets Qt6::Core Qt6::Test)
set_target_properties(test_editor_settings_widget PROPERTIES QT_WIX OFF)
add_test(NAME editor_settings_widget COMMAND test_editor_settings_widget)
set_tests_properties(editor_settings_widget PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_skin_upload_widget tests/test_skin_upload_widget.cpp gui/SkinUploadWidget.cpp)
target_include_directories(test_skin_upload_widget PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_skin_upload_widget PRIVATE Qt6::Widgets Qt6::Core Qt6::Test)
set_target_properties(test_skin_upload_widget PROPERTIES QT_WIX OFF)
add_test(NAME skin_upload_widget COMMAND test_skin_upload_widget)
set_tests_properties(skin_upload_widget PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")


add_executable(test_update_manager tests/test_update_manager.cpp core/UpdateManager.cpp core/UpdateManagerHMAC.cpp)
target_sources(test_update_manager PRIVATE core/FriendlyError.cpp)
target_include_directories(test_update_manager PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_update_manager PRIVATE Qt6::Core Qt6::Network)
add_test(NAME update_manager COMMAND test_update_manager)

if(LibFuzzer_FOUND)
    add_executable(fuzz_manifest_parser tests/fuzz/fuzz_manifest_parser.cpp updates/UpdateManifest.cpp)
    target_include_directories(fuzz_manifest_parser PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(fuzz_manifest_parser PRIVATE Qt6::Core LibFuzzer)
endif()

add_subdirectory(auth)
add_subdirectory(core)
add_subdirectory(minecraft)

# Hostile memory values (0, negative, absurd) must be clamped before they
# reach the JVM as -Xmx/-Xms. Needs the instance/launch library.
add_executable(test_memory_clamp tests/test_memory_clamp.cpp core/SettingsStore.cpp)
target_include_directories(test_memory_clamp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_memory_clamp PRIVATE launcher_minecraft Qt6::Core)
add_test(NAME memory_clamp COMMAND test_memory_clamp)

# The RAM hint ("8 GB total, 6 GB allowed") and the pre-launch memory guard
# must agree on the same numbers.
add_executable(test_system_memory tests/test_system_memory.cpp)
target_include_directories(test_system_memory PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_system_memory PRIVATE launcher_core Qt6::Core)
add_test(NAME system_memory COMMAND test_system_memory)

# A game that dies of memory pressure must be explained with the RAM panel's
# numbers; other crashes keep the generic message.
add_executable(test_game_exit_diagnostics tests/test_game_exit_diagnostics.cpp)
target_include_directories(test_game_exit_diagnostics PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_game_exit_diagnostics PRIVATE launcher_minecraft Qt6::Core)
add_test(NAME game_exit_diagnostics COMMAND test_game_exit_diagnostics)

# Every kind of launch/download error must become a plain-language message.
add_executable(test_friendly_error tests/test_friendly_error.cpp)
target_include_directories(test_friendly_error PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_friendly_error PRIVATE launcher_core Qt6::Core)
add_test(NAME friendly_error COMMAND test_friendly_error)

# The crash report's client-side log pre-flight: only unambiguous attack
# payloads are refused, a normal stack trace always passes.
add_executable(test_log_safety_scanner
    tests/test_log_safety_scanner.cpp
    core/LogSafetyScanner.cpp
)
target_include_directories(test_log_safety_scanner PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_log_safety_scanner PRIVATE Qt6::Core Qt6::Test)
add_test(NAME log_safety_scanner COMMAND test_log_safety_scanner)

# The game-process launcher and the update checker must also hand the UI a
# plain Hungarian explanation instead of their raw English text.
add_executable(test_friendly_error_paths
    tests/test_friendly_error_paths.cpp
    core/GameLauncher.cpp
    game/JavaDetector.cpp
    core/UpdateManager.cpp
    core/UpdateManagerHMAC.cpp
    core/FriendlyError.cpp
)
target_include_directories(test_friendly_error_paths PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_friendly_error_paths PRIVATE Qt6::Core Qt6::Network)
add_test(NAME friendly_error_paths COMMAND test_friendly_error_paths)

add_executable(MinecraftLauncher
    main.cpp
    gui/SkinView.cpp
    gui/SkinView.h
    gui/SkinEditOverlay.cpp
    gui/SkinEditOverlay.h
    gui/LauncherWindow.cpp
    gui/LauncherWindow.h
    gui/TitleBar.cpp
    gui/TitleBar.h
    gui/AuthView.cpp
    gui/AuthView.h
    gui/Theme.cpp
    gui/Theme.h
    gui/WindowGeometry.cpp
    gui/WindowGeometry.h
    gui/ServerConfig.cpp
    gui/ServerConfig.h
    gui/HubBackdrop.cpp
    gui/HubBackdrop.h
    gui/CrashReportDialog.cpp
    gui/CrashReportDialog.h
    core/LogSafetyScanner.cpp
    core/LogSafetyScanner.h
    gui/ConfirmDialog.cpp
    gui/ConfirmDialog.h
    ui/SkinPreviewWidget.cpp
    ui/SkinPreviewWidget.h
    core/SystemMotion.cpp
    core/BaseInstance.cpp
    core/InstanceList.cpp
    core/InstancePersistence.cpp
    core/SkinModel.cpp
    core/SkinCache.cpp
    core/SkinSlotStore.cpp
    core/SkinSlotStore.h
    core/SettingsStore.cpp
    core/RotatingFileLogger.cpp
    core/FileIntegrity.cpp
    core/HWIDExtractor.cpp
    game/JavaDetector.cpp
    # The dead launch path (hardcoded classpath, token on the command line) is
    # gone. LauncherPartLaunch is the only way a game starts.
    app/AppStartup.cpp
    app/LegacyDataMigration.cpp
    app/LegacyDataMigration.h
    app/UpdateManagerSource.cpp
    core/UpdateManager.cpp
    core/UpdateManagerHMAC.cpp
    minecraft/MinecraftInstance.cpp
    minecraft/PackProfile.cpp
    # InstanceProvisioner owns a Q_OBJECT. Compiling it here as well (the same
    # pattern as the two sources above) keeps its meta-object in this target,
    # so the linker never has to pull the archive's mocs_compilation object and
    # duplicate every other meta-object.
    minecraft/InstanceProvisioner.cpp
    minecraft/InstanceContentSync.cpp
    minecraft/ModScanner.cpp
    # Same Q_OBJECT pattern as above: keep the downloader meta-objects in this
    # target so the linker never pulls the library's mocs object.
    core/DownloadAsset.cpp
    core/DownloadQueue.cpp
    launch/LaunchTask.cpp
    launch/LaunchStep.cpp
    launch/java/JavaVersion.cpp
    # JavaProvisioner owns a Q_OBJECT too; same reason as InstanceProvisioner.
    launch/java/JavaProvisioner.cpp
    launch/steps/ClaimAuthSession.cpp
    launch/steps/ExtractNatives.cpp
    launch/steps/LauncherPartLaunch.cpp
    launch/steps/ResolveAssets.cpp
    launch/steps/ResolveLibraries.cpp
    launch/steps/VerifyJava.cpp
    updates/UpdateManifest.cpp
    updates/UpdateChecker.cpp
    # BareLauncher brand artwork (nether-portal icon in 16..256 px), embedded
    # as a Qt resource so the installed launcher needs no extra files next to
    # the exe.
    resources/branding.qrc
)

target_include_directories(MinecraftLauncher PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/ui
)

# The launcher is a GUI application: starting it must not open a console window.
# Without this the binary was built for the console subsystem, so every start
# left an empty cmd window on screen next to the real window. --version still
# prints, because main.cpp attaches to the console of the process that started
# it instead of relying on one being allocated.
# The installed executable is BareLauncher.exe; the CMake target keeps its
# historical name so existing build scripts and tests continue to work.
set_target_properties(MinecraftLauncher PROPERTIES
    WIN32_EXECUTABLE TRUE
    OUTPUT_NAME "BareLauncher"
)

target_link_libraries(MinecraftLauncher PRIVATE
    launcher_auth launcher_core launcher_minecraft Qt6::Core Qt6::Network Qt6::Widgets
)

# The HMAC key that authenticates the update manifest is taken from the build
# environment at configure time and compiled into the executable, so an
# installed launcher can check for updates without extra setup. It never lives
# in the repository; runtime MCSERVER_UPDATE_SIGNING_KEY still overrides it.
if(DEFINED ENV{MCSERVER_UPDATE_SIGNING_KEY} AND NOT "$ENV{MCSERVER_UPDATE_SIGNING_KEY}" STREQUAL "")
    target_compile_definitions(MinecraftLauncher PRIVATE
        MCSERVER_UPDATE_SIGNING_KEY_DEFAULT="$ENV{MCSERVER_UPDATE_SIGNING_KEY}")
endif()

# ExtractNatives.cpp is compiled directly into this executable and uses Qt's
# private QZipReader (Qt 6.6 has no public zip API). PRIVATE only: the private
# include directories must not leak into anything else.
target_link_libraries(MinecraftLauncher PRIVATE Qt6::CorePrivate)

# SkinClient is used only by the GUI executable and is not part of launcher_core
# or launcher_auth, so it must be compiled here. BackendAuthClient arrives
# through launcher_auth and must NOT be listed here as well (duplicate MOC
# symbols break the link).
target_sources(MinecraftLauncher PRIVATE
    core/SkinClient.cpp
    core/ServerStatus.cpp
    core/ServerStatus.h
)

if(WIN32)
    # Executable icon + version info (BareLauncher / nether-portal icon).
    target_sources(MinecraftLauncher PRIVATE resources/barelauncher.rc)
    target_link_libraries(MinecraftLauncher PRIVATE bcrypt crypt32 iphlpapi wbemuuid ole32 oleaut32)
endif()

if(MSVC)
    target_compile_options(MinecraftLauncher PRIVATE /W4 /WX)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "(GNU|Clang)")
    target_compile_options(MinecraftLauncher PRIVATE -Wall -Wextra -Werror)
endif()

if(WIN32)
    get_target_property(QT_CORE_PATH Qt6::Core IMPORTED_LOCATION_RELEASE)
    if(NOT QT_CORE_PATH)
        get_target_property(QT_CORE_PATH Qt6::Core IMPORTED_LOCATION)
    endif()
    get_filename_component(QT_BIN_DIR "${QT_CORE_PATH}" DIRECTORY)
    set(QT_PLATFORM_SRC "${QT_BIN_DIR}/../plugins/platforms/qwindows.dll")

    # Qt's TLS backend (OpenSSL) is loaded at runtime. Stage the OpenSSL 3 DLLs
    # next to the launcher when they can be found, otherwise HTTPS backends fail
    # with "No functional TLS backend was found" on a machine without OpenSSL.
    find_file(OPENSSL_SSL_DLL NAMES libssl-3-x64.dll
        HINTS "${QT_BIN_DIR}" "$ENV{OPENSSL_DIR}/bin")
    find_file(OPENSSL_CRYPTO_DLL NAMES libcrypto-3-x64.dll
        HINTS "${QT_BIN_DIR}" "$ENV{OPENSSL_DIR}/bin")
    if(OPENSSL_SSL_DLL AND OPENSSL_CRYPTO_DLL)
        set(OPENSSL_RUNTIME_DLLS "${OPENSSL_SSL_DLL}" "${OPENSSL_CRYPTO_DLL}")
    else()
        set(OPENSSL_RUNTIME_DLLS "")
        message(WARNING "OpenSSL 3 DLLs not found: HTTPS backends will not work "
                        "at runtime. Install OpenSSL 3 or set OPENSSL_DIR.")
    endif()

    # A GCC/MinGW build needs its own C++ runtime next to the executable; without
    # it the launcher cannot start on a machine that has no toolchain installed.
    set(MINGW_RUNTIME_DLLS "")
    if(MINGW)
        get_filename_component(MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(_runtime libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            find_file(MINGW_RUNTIME_${_runtime} NAMES "${_runtime}" HINTS "${MINGW_BIN_DIR}")
            if(MINGW_RUNTIME_${_runtime})
                list(APPEND MINGW_RUNTIME_DLLS "${MINGW_RUNTIME_${_runtime}}")
            endif()
        endforeach()
    endif()
    # Qt6Test is a shared library too: the test executables link it, so without
    # it next to them they abort with 0xc0000135 (STATUS_DLL_NOT_FOUND).
    set(QT_TEST_DLL "")
    if(EXISTS "${QT_BIN_DIR}/Qt6Test.dll")
        set(QT_TEST_DLL "${QT_BIN_DIR}/Qt6Test.dll")
    endif()
    add_custom_target(stage_qt_runtime ALL
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${QT_BIN_DIR}/Qt6Core.dll"
            "${QT_BIN_DIR}/Qt6Gui.dll"
            "${QT_BIN_DIR}/Qt6Network.dll"
            "${QT_BIN_DIR}/Qt6Widgets.dll"
            ${QT_TEST_DLL}
            ${OPENSSL_RUNTIME_DLLS}
            ${MINGW_RUNTIME_DLLS}
            $<TARGET_FILE_DIR:MinecraftLauncher>/
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:MinecraftLauncher>/platforms"
        # Copy the whole platform plugin directory (not just qwindows.dll): a
        # binary next to a partial platforms/ directory makes Qt stop searching
        # there, so the offscreen plugin used by the GUI tests would be missing.
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${QT_BIN_DIR}/../plugins/platforms"
            "$<TARGET_FILE_DIR:MinecraftLauncher>/platforms"
        # The TLS backends are Qt plugins too (qopensslbackend.dll). Without the
        # tls/ directory Qt reports "TLS initialization failed" and HTTPS is
        # unusable even when the OpenSSL DLLs are present next to the binary.
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${QT_BIN_DIR}/../plugins/tls"
            "$<TARGET_FILE_DIR:MinecraftLauncher>/tls"
        COMMENT "Staging Qt runtime next to launcher"
        DEPENDS MinecraftLauncher
    )
    add_dependencies(stage_qt_runtime MinecraftLauncher)
endif()

# Every test executable is compiled with the same warnings-as-errors gate as the
# launcher, so test-only translation units cannot hide behind a weaker
# configuration. Targets must be listed after they exist, hence this late block.
set(LAUNCHER_TEST_TARGETS
    test_hwid
    test_settings
    test_update_manifest
    test_skin_model
    test_backend_contract
    test_settings_store
    test_mod_scanner
    test_instance_provisioning
    test_java_provisioning
    test_skin_cache
    test_skin_slots
    test_rotating_logger
    test_update_checker
    test_file_integrity
    test_editor_config
    test_skin_client
    test_download_asset
    test_download_queue
    test_java_detector
    test_game_paths
    test_game_launcher
    test_editor_settings_widget
    test_skin_upload_widget
    test_update_manager
    test_friendly_error
    test_friendly_error_paths
)
foreach(_test_target IN LISTS LAUNCHER_TEST_TARGETS)
    if(MSVC)
        target_compile_options(${_test_target} PRIVATE /W4 /WX)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "(GNU|Clang)")
        target_compile_options(${_test_target} PRIVATE -Wall -Wextra -Werror)
    endif()
endforeach()

if(LibFuzzer_FOUND)
    if(MSVC)
        target_compile_options(fuzz_manifest_parser PRIVATE /W4 /WX)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "(GNU|Clang)")
        target_compile_options(fuzz_manifest_parser PRIVATE -Wall -Wextra -Werror)
    endif()
endif()

enable_testing()

add_executable(test_token_storage tests/test_token_storage.cpp auth/TokenStorage.cpp)
target_include_directories(test_token_storage PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_token_storage PRIVATE Qt6::Core)
if(WIN32)
    target_link_libraries(test_token_storage PRIVATE crypt32)
endif()
add_test(NAME token_storage COMMAND test_token_storage)

add_executable(test_session_manager
    tests/test_session_manager.cpp
    auth/SessionManager.cpp
    auth/BackendAuthClient.cpp
    auth/TokenStorage.cpp
    core/HWIDExtractor.cpp
)
target_include_directories(test_session_manager PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_session_manager PRIVATE Qt6::Core Qt6::Network Qt6::Test)
if(WIN32)
    target_link_libraries(test_session_manager PRIVATE bcrypt iphlpapi crypt32)
endif()
add_test(NAME session_manager COMMAND test_session_manager)

add_executable(test_resolve_libraries tests/test_resolve_libraries.cpp)
target_include_directories(test_resolve_libraries PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_resolve_libraries PRIVATE
    launcher_auth launcher_core launcher_minecraft Qt6::Core Qt6::Network)
add_test(NAME resolve_libraries COMMAND test_resolve_libraries)

add_executable(test_resolve_assets tests/test_resolve_assets.cpp)
target_include_directories(test_resolve_assets PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_resolve_assets PRIVATE
    launcher_auth launcher_core launcher_minecraft Qt6::Core Qt6::Network)
add_test(NAME resolve_assets COMMAND test_resolve_assets)

# The assembled 1.21.11 command line must be runnable (real classpath, metadata
# main class, --assetIndex, --quickPlayMultiplayer) and must not leak the
# session token onto the command line.
add_executable(test_launch_command tests/test_launch_command.cpp)
target_include_directories(test_launch_command PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_launch_command PRIVATE
    launcher_auth launcher_core launcher_minecraft Qt6::Core Qt6::Network)
add_test(NAME launch_command COMMAND test_launch_command)

# Saving an instance must preserve the launch metadata it does not own.
add_executable(test_pack_profile tests/test_pack_profile.cpp)
target_include_directories(test_pack_profile PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_pack_profile PRIVATE
    launcher_auth launcher_core launcher_minecraft Qt6::Core Qt6::Network)
add_test(NAME pack_profile COMMAND test_pack_profile)

# Native extraction: the native jars ResolveLibraries resolved must be unpacked
# into the natives dir, and a hostile archive must not escape it. The test builds
# and reads real jars, so it needs Qt's private zip classes; the private include
# stays in this test-only translation unit.
add_executable(test_extract_natives tests/test_extract_natives.cpp)
target_include_directories(test_extract_natives PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_extract_natives PRIVATE
    launcher_minecraft Qt6::Core Qt6::CorePrivate)
add_test(NAME extract_natives COMMAND test_extract_natives)

# Startup wiring: every qInfo/qWarning must reach a rotating log file, and the
# update check must never block the window. Tested here rather than trusted,
# because this code runs before the window exists.
add_executable(test_app_startup
    tests/test_app_startup.cpp
    app/AppStartup.cpp
    app/UpdateManagerSource.cpp
    core/RotatingFileLogger.cpp
    core/UpdateManager.cpp
    core/UpdateManagerHMAC.cpp
    core/FriendlyError.cpp
)
target_include_directories(test_app_startup PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_app_startup PRIVATE Qt6::Core Qt6::Network)
add_test(NAME app_startup COMMAND test_app_startup)

# One-time migration of the old MinecraftServerLauncher data directories to
# the BareLauncher identity: atomic rename, copy fallback, never overwrite.
add_executable(test_legacy_data_migration
    tests/test_legacy_data_migration.cpp
    app/LegacyDataMigration.cpp
    app/LegacyDataMigration.h
)
target_include_directories(test_legacy_data_migration PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_legacy_data_migration PRIVATE Qt6::Core Qt6::Test)
add_test(NAME legacy_data_migration COMMAND test_legacy_data_migration)

# These two targets are defined after LAUNCHER_TEST_TARGETS, so apply the same
# warnings-as-errors gate here explicitly.
foreach(_late_test IN ITEMS test_launch_command test_pack_profile test_extract_natives test_app_startup test_legacy_data_migration)
    if(MSVC)
        target_compile_options(${_late_test} PRIVATE /W4 /WX)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "(GNU|Clang)")
        target_compile_options(${_late_test} PRIVATE -Wall -Wextra -Werror)
    endif()
endforeach()

# GUI foundation of the redesigned launcher (docs/LAUNCHER_GUI_DESIGN.md):
# design tokens, window sizing rules, the server-config data model and the auth
# card. Offscreen and network-free, like the rest of the launcher tests.
add_executable(test_launcher_gui
    tests/test_launcher_gui.cpp
    gui/Theme.cpp
    gui/Theme.h
    gui/WindowGeometry.cpp
    gui/WindowGeometry.h
    gui/ServerConfig.cpp
    gui/ServerConfig.h
    gui/HubBackdrop.cpp
    gui/HubBackdrop.h
    core/SystemMotion.cpp
    gui/AuthView.cpp
    gui/AuthView.h
)
target_include_directories(test_launcher_gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_launcher_gui PRIVATE Qt6::Widgets Qt6::Core Qt6::Network Qt6::Test)
if(MSVC)
    target_compile_options(test_launcher_gui PRIVATE /W4 /WX)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "(GNU|Clang)")
    target_compile_options(test_launcher_gui PRIVATE -Wall -Wextra -Werror)
endif()
add_test(NAME launcher_gui COMMAND test_launcher_gui)
set_tests_properties(launcher_gui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The application shell: one auth entry screen, one hub composition and the
# settings overlay. These tests run the real window offscreen and never start a
# JVM; the launch pipeline is covered by test_launcher_play's replacement
# (launch/* tests) plus test_launcher_window's disabled-play case.
add_executable(test_launcher_window
    tests/test_launcher_window.cpp
    gui/SkinView.cpp
    gui/SkinView.h
    gui/SkinEditOverlay.cpp
    gui/SkinEditOverlay.h
    gui/LauncherWindow.cpp
    gui/LauncherWindow.h
    gui/TitleBar.cpp
    gui/TitleBar.h
    gui/AuthView.cpp
    gui/AuthView.h
    gui/Theme.cpp
    gui/Theme.h
    gui/WindowGeometry.cpp
    gui/WindowGeometry.h
    gui/ServerConfig.cpp
    gui/ServerConfig.h
    gui/HubBackdrop.cpp
    gui/HubBackdrop.h
    gui/CrashReportDialog.cpp
    gui/CrashReportDialog.h
    core/LogSafetyScanner.cpp
    core/LogSafetyScanner.h
    gui/ConfirmDialog.cpp
    gui/ConfirmDialog.h
    ui/SkinPreviewWidget.cpp
    ui/SkinPreviewWidget.h
    core/SkinClient.cpp
    core/SkinSlotStore.cpp
    core/SettingsStore.cpp
    core/SystemMemory.cpp
    core/SystemMotion.cpp
    core/FriendlyError.cpp
    core/PathDisplay.cpp
    auth/BackendAuthClient.cpp
    auth/SessionManager.cpp
    auth/TokenStorage.cpp
    core/HWIDExtractor.cpp
    updates/UpdateChecker.cpp
    updates/UpdateChecker.h
    game/JavaDetector.cpp
    core/ServerStatus.cpp
    core/ServerStatus.h
    resources/branding.qrc
)
target_include_directories(test_launcher_window PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/ui
)
target_link_libraries(test_launcher_window PRIVATE
    launcher_minecraft
    Qt6::Widgets
    Qt6::Core
    Qt6::Network
    Qt6::Test
)
if(WIN32)
    target_link_libraries(test_launcher_window PRIVATE bcrypt iphlpapi crypt32)
endif()
if(MSVC)
    target_compile_options(test_launcher_window PRIVATE /W4 /WX)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "(GNU|Clang)")
    target_compile_options(test_launcher_window PRIVATE -Wall -Wextra -Werror)
endif()
set_target_properties(test_launcher_window PROPERTIES QT_WIX OFF)
add_test(NAME launcher_window COMMAND test_launcher_window)
set_tests_properties(launcher_window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

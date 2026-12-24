# SPDX-License-Identifier: GPL-3.0-only
# The minecraft instance and launch subsystems are mutually dependent
# (MinecraftInstance::createLaunchTask assembles the launch steps, and the
# steps operate on MinecraftInstance), so they are built as one library.
add_library(launcher_minecraft STATIC
    MinecraftInstance.h
    MinecraftInstance.cpp
    PackProfile.h
    PackProfile.cpp
    VersionManifestBuilder.h
    VersionManifestBuilder.cpp
    InstanceProvisioner.h
    InstanceProvisioner.cpp
    InstanceContentSync.h
    InstanceContentSync.cpp
    JarFingerprint.h
    JarFingerprint.cpp
    IntegritySnapshot.h
    IntegritySnapshot.cpp
    # Instance content downloads (InstanceContentSync) use the shared downloader.
    ../core/DownloadAsset.h
    ../core/DownloadAsset.cpp
    ../core/DownloadQueue.h
    ../core/DownloadQueue.cpp
    ../core/FileIntegrity.h
    ../core/FileIntegrity.cpp
    # Classpath construction for the launch command line (GamePaths is the
    # single implementation; it refuses jars outside the library dir).
    ../core/GamePaths.h
    ../core/GamePaths.cpp
    ../launch/LaunchTask.h
    ../launch/LaunchTask.cpp
    ../launch/LaunchStep.h
    ../launch/LaunchStep.cpp
    ../launch/NativePlatform.h
    ../launch/NativePlatform.cpp
    ../launch/PathGuards.h
    ../launch/PathGuards.cpp
    ../launch/GameWindowProbe.h
    ../launch/GameWindowProbe.cpp
    ../launch/steps/ClaimAuthSession.h
    ../launch/steps/ClaimAuthSession.cpp
    ../launch/steps/ResolveLibraries.h
    ../launch/steps/ResolveLibraries.cpp
    ../launch/steps/ResolveAssets.h
    ../launch/steps/ResolveAssets.cpp
    ../launch/steps/ExtractNatives.h
    ../launch/steps/ExtractNatives.cpp
    ../launch/steps/VerifyJava.h
    ../launch/steps/VerifyJava.cpp
    ../launch/steps/LauncherPartLaunch.h
    ../launch/steps/LauncherPartLaunch.cpp
    ../launch/java/JavaInstall.h
    ../launch/java/JavaVersion.h
    ../launch/java/JavaVersion.cpp
    ../launch/java/JavaProvisioner.h
    ../launch/java/JavaProvisioner.cpp
)
target_include_directories(launcher_minecraft PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
# ExtractNatives.cpp uses Qt's private QZipReader (Qt 6.6 has no public zip
# API). The dependency is PRIVATE, so the private include directories reach that
# one translation unit and no public header of this library depends on them.
target_link_libraries(launcher_minecraft PUBLIC launcher_core Qt6::Core Qt6::Network)
if(WIN32)
    # GameWindowProbe uses EnumWindows/GetWindowTextW for the window wait phase.
    target_link_libraries(launcher_minecraft PUBLIC user32)
endif()
target_link_libraries(launcher_minecraft PRIVATE Qt6::CorePrivate)

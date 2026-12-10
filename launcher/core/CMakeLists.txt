# SPDX-License-Identifier: GPL-3.0-only
add_library(launcher_core STATIC
    BaseInstance.h
    BaseInstance.cpp
    InstanceList.h
    InstanceList.cpp
    InstancePersistence.h
    InstancePersistence.cpp
    InstanceTypes.h
    ServerInstance.h
    ServerInstance.cpp
    SystemMemory.h
    SystemMemory.cpp
    GameExitDiagnostics.h
    GameExitDiagnostics.cpp
    FriendlyError.h
    FriendlyError.cpp
    CredentialRules.h
    CredentialRules.cpp
    PathDisplay.h
    PathDisplay.cpp
    JoinTicketHandoff.h
    JoinTicketHandoff.cpp
)
target_include_directories(launcher_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(launcher_core PUBLIC Qt6::Core)

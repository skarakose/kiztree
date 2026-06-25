cmake_minimum_required(VERSION 4.1)
project(kiztree)

set(CMAKE_CXX_STANDARD 26)

# Qt and KDE require these for code generation (MOC, UI, Resources)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# Find TBB for parallel algorithms
find_package(TBB REQUIRED)

# Find Qt6 components
find_package(Qt6 REQUIRED COMPONENTS Widgets)

# Find KDE Frameworks components
find_package(ECM REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

find_package(KF6 REQUIRED COMPONENTS
        WidgetsAddons
        CoreAddons
        Solid
        KIO
        XmlGui
)

# Find PkgConfig
find_package(PkgConfig REQUIRED)

# Check for both ext2fs and com_err
pkg_check_modules(EXT2FS REQUIRED ext2fs com_err)

# 1. THE HELPER (The disk scanner - runs as root via pkexec)
add_executable(kiztree-scanner-helper
        main_helper.cpp
        ScannerEngine.h
        scanners/NtfsScannerEngine.cpp
        scanners/NtfsScannerEngine.h
        scanners/Ext4ScannerEngine.cpp
        scanners/Ext4ScannerEngine.h
        scanners/BtrfsScannerEngine.cpp
        scanners/BtrfsScannerEngine.h
        ScannerUtils.cpp
        ScannerUtils.h
        Version.h
)

# Link the libraries and include directories found by pkg-config
target_link_libraries(kiztree-scanner-helper
        PRIVATE
        ${EXT2FS_LIBRARIES}
)
target_include_directories(kiztree-scanner-helper PRIVATE ${EXT2FS_INCLUDE_DIRS})

# 2. THE GUI (The user interface - runs as normal user)
add_executable(kiztree
        main.cpp
        FileModel.cpp
        FileModel.h
        TreeModel.cpp
        TreeModel.h
        TreeEngine.h
        ExtensionModel.cpp
        ExtensionModel.h
        PercentBarDelegate.cpp
        PercentBarDelegate.h
        FilterState.h
        GuiUtils.cpp
        GuiUtils.h
        MainWindow.cpp
        MainWindow.h
        ScannerEngine.h
        ScannerManager.cpp
        ScannerManager.h
        Version.h
)

target_link_libraries(kiztree
        PRIVATE
        TBB::tbb
        Qt6::Widgets
        KF6::WidgetsAddons
        KF6::CoreAddons
        KF6::Solid
        KF6::KIOWidgets
        KF6::KIOFileWidgets
        KF6::KIOGui
        KF6::XmlGui
)

include(KDEInstallDirs)

# Install the binaries
install(TARGETS kiztree kiztree-scanner-helper DESTINATION ${KDE_INSTALL_BINDIR})

# Install the .desktop file
install(PROGRAMS net.kiztree.kiztree.desktop DESTINATION ${KDE_INSTALL_APPDIR})

# Install the Polkit policy
install(FILES net.kiztree.kiztree.policy DESTINATION ${KDE_INSTALL_DATADIR}/polkit-1/actions)

# Install the Polkit rule for passwordless execution
install(FILES net.kiztree.kiztree.rules DESTINATION ${KDE_INSTALL_DATADIR}/polkit-1/rules.d)

# Add an uninstall target
if(NOT TARGET uninstall)
    configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake_uninstall.cmake.in"
            "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
            IMMEDIATE @ONLY)

    add_custom_target(uninstall
            COMMAND ${CMAKE_COMMAND} -P "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake")
endif()

cmake_minimum_required(VERSION 3.22)
project(scouter VERSION 0.1.0 LANGUAGES CXX)

set(QT_MIN_VERSION 6.7.0)
set(KF_MIN_VERSION 6.10.0)

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMInstallIcons)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui GuiPrivate Widgets Svg DBus Concurrent ShaderTools)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    CoreAddons I18n KIO XmlGui Parts ConfigWidgets ColorScheme IconThemes Bookmarks
    Solid WindowSystem ItemViews WidgetsAddons DBusAddons FileMetaData Baloo BalooWidgets
    Completion JobWidgets Service)

add_compile_definitions(QT_NO_KEYWORDS TRANSLATION_DOMAIN="scouter")
remove_definitions(-DQT_NO_CAST_FROM_ASCII -DQT_NO_CAST_TO_ASCII -DQT_NO_CAST_FROM_BYTEARRAY)

add_subdirectory(src)
if(BUILD_TESTING)
    add_subdirectory(autotests)
endif()

install(FILES data/org.kde.scouter.desktop DESTINATION ${KDE_INSTALL_APPDIR})

# App icon (hicolor theme, "org.kde.scouter"); source image: data/icons/scouter-icon-source.png
file(GLOB SCOUTER_ICONS ${CMAKE_SOURCE_DIR}/data/icons/*-apps-org.kde.scouter.png)
ecm_install_icons(ICONS ${SCOUTER_ICONS} DESTINATION ${KDE_INSTALL_ICONDIR} THEME hicolor)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)

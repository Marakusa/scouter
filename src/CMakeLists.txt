# Everything but main(): shared by the app and the GUI autotests.
add_library(scouter_core OBJECT
    mainwindow.cpp
    mainwindow_actions.cpp
    launch.cpp
    dbus/filemanager1.cpp
    theme/theme.cpp
    theme/icons.cpp
    titlebar/windowbuttons.cpp
    titlebar/framelesshelper.cpp
    titlebar/toolbararea.cpp
    titlebar/chrome.cpp
    glass/glasslayer.cpp
    sidebar/sidebar.cpp
    sidebar/rclonemanager.cpp
    view/sortfilterproxy.cpp
    view/fileitemdelegate.cpp
    view/fileviews.cpp
    view/viewcontainer.cpp
    ops/tags.cpp
    panels/previewpane.cpp
    panels/terminalpanel.cpp
    settings/settingsdialog.cpp
    scouterui.qrc
)

target_include_directories(scouter_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

qt6_add_shaders(scouter_core "glass_shaders"
    PREFIX "/shaders"
    BASE glass
    FILES
        glass/glass.vert
        glass/glass.frag
)

target_link_libraries(scouter_core PUBLIC
    Qt6::Widgets Qt6::GuiPrivate Qt6::Svg Qt6::DBus Qt6::Concurrent
    KF6::CoreAddons KF6::I18n KF6::KIOCore KF6::KIOGui KF6::KIOWidgets KF6::KIOFileWidgets
    KF6::XmlGui KF6::Parts KF6::ConfigWidgets KF6::ColorScheme KF6::IconThemes
    KF6::Bookmarks KF6::BookmarksWidgets KF6::Solid KF6::WindowSystem KF6::ItemViews
    KF6::WidgetsAddons KF6::DBusAddons KF6::FileMetaData KF6::Baloo KF6::BalooWidgets
    KF6::Completion KF6::JobWidgets KF6::Service
)

add_executable(scouter main.cpp)
target_link_libraries(scouter PRIVATE scouter_core)

install(TARGETS scouter ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})

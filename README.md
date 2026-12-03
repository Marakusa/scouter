# Scouter (File Manager)

<img width="1149" height="742" alt="image" src="https://github.com/user-attachments/assets/9bad6ae5-aaad-4c16-8493-22439ada507c" />

## Build and install

Needs Qt 6.7+, KDE Frameworks 6.10+ and Extra CMake Modules (on Arch: `base-devel cmake ninja extra-cmake-modules qt6-base qt6-svg qt6-shadertools ki18n kxmlgui kparts
kconfigwidgets kcolorscheme kiconthemes kbookmarks solid kitemviews kwidgetsaddons kdbusaddons kfilemetadata
baloo baloo-widgets kcompletion kjobwidgets kio kservice`).

```sh
cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

## Command line

```sh
scouter [urls…]                     # open folders (one tab each)
scouter --split | --new-window      # split view / force a new window
scouter --admin                     # administrator mode (needs kio-admin)
scouter --set-default-file-manager  # make Scouter the default file manager, then exit
scouter --unset-default-file-manager  # go back to the previous one, then exit
```

Being the default file manager means Scouter opens folders (`inode/directory`) and answers
"Show in folder" requests from other apps (`org.freedesktop.FileManager1`). The same switch
is in Scouter's settings.

# ChuffHUD's canvas is a private QML module owned by WHAT. No standalone app/tray.
qt_policy(SET QTP0004 NEW)
qt_add_library(what_desktop STATIC)
set_source_files_properties(controls/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(what_desktop
    URI WHAT.Desktop
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/WHAT/Desktop"
    NO_PLUGIN
    QML_FILES
        BoardLayout.js
        AppSidebar.qml
        BoardInspector.qml
        WidgetInspector.qml
        controls/IconPicker.qml
        controls/WidgetIconEditor.qml
        controls/WidgetIconColorEditor.qml
        controls/AccentColorEditor.qml
        controls/InspectorField.qml
        controls/WidgetScroll.qml
        controls/Theme.qml
        controls/Glyph.qml
        controls/GridGlow.qml
        controls/WhatDesktopLogo.qml
        controls/BackgroundColorEditor.qml
        controls/RailButton.qml
        controls/ActionButton.qml
        controls/QuietButton.qml
        controls/InputField.qml
        controls/OptionCheckBox.qml
        controls/ValueSlider.qml
        controls/ChoiceBox.qml
        controls/MenuMotion.qml
        controls/ThemedMenu.qml
        controls/ThemedMenuItem.qml
        Main.qml
        WidgetBoard.qml
        WidgetCard.qml
        widgets/SettingsWidget.qml
        widgets/ProfilesWidget.qml
        widgets/ProfileSwitcher.qml
        GraphHUD.qml
        widgets/HUDPerformanceWidget.qml
        contexts/ContextMenu1.qml
        contexts/WidgetContext.qml
        widgets/HomeMarkerWidget.qml
        widgets/JumpLinkWidget.qml
        widgets/GridSettingsWidget.qml
)
target_sources(what_desktop PRIVATE
    ../../src/modules/desktop/WhatDesktop.h
    ../../src/modules/desktop/WhatDesktop.cpp
    ../../src/modules/desktop/DesktopArchive.h
    ../../src/modules/desktop/DesktopArchive.cpp
    ../../src/modules/desktop/DesktopBackend.h
    ../../src/modules/desktop/DesktopBackend.cpp
    ../../src/modules/desktop/DesktopIconLibrary.h
    ../../src/modules/desktop/DesktopIconLibrary.cpp
    ../../src/modules/desktop/DesktopSettingsStore.h
    ../../src/modules/desktop/DesktopSettingsStore.cpp
    ../../src/modules/desktop/DesktopWindowPlacement.h
    ../../src/modules/desktop/DesktopWindowPlacement.cpp
)
target_include_directories(what_desktop PUBLIC ../../src)
target_compile_definitions(what_desktop PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(what_desktop PUBLIC Qt6::Quick PRIVATE Qt6::QuickControls2 Qt6::Widgets Qt6::Concurrent)
if(WIN32)
    target_link_libraries(what_desktop PRIVATE dwmapi)
endif()
qt_add_shaders(what_desktop desktop_shaders
    PREFIX /what/desktop BATCHABLE
    FILES shaders/grid.vert shaders/grid.frag shaders/menu-distortion.frag)
qt_add_resources(what_desktop desktop_mdi
    PREFIX /what/desktop/mdi BASE mdi
    FILES mdi/catalog.json mdi/provenance.json mdi/licenses/Apache-2.0.txt
          mdi/licenses/MIT.txt mdi/licenses/Pictogrammers-LICENSE.txt mdi/licenses/NOTICE.txt)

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
        ProfileImportReview.qml
        WidgetInspector.qml
        WidgetStudio.qml
        WidgetGallery.qml
        WidgetSample.qml
        WidgetYamlEditor.qml
        TemplateFields.js
        WidgetTemplateValue.qml
        WidgetTemplateSet.qml
        WidgetTemplateEditor.qml
        controls/IconPicker.qml
        controls/WidgetIconEditor.qml
        controls/WidgetIconColorEditor.qml
        controls/AccentColorEditor.qml
        controls/InspectorField.qml
        controls/WidgetScroll.qml
        controls/Theme.qml
        controls/Glyph.qml
        controls/GridGlow.qml
        controls/GridPopup.qml
        controls/WhatDesktopLogo.qml
        controls/BackgroundColorEditor.qml
        controls/RailButton.qml
        controls/ActionButton.qml
        controls/QuietButton.qml
        controls/ReadyRepeater.qml
        controls/InputField.qml
        controls/OptionCheckBox.qml
        controls/ValueSlider.qml
        controls/ChoiceBox.qml
        controls/MenuMotion.qml
        controls/ThemedMenu.qml
        controls/ThemedMenuItem.qml
        Main.qml
        WidgetBoard.qml
        lovelace/LovelaceDashboard.qml
        lovelace/LovelacePageLinker.qml
        lovelace/LovelaceCard.qml
        lovelace/NestedCard.qml
        lovelace/LovelaceLeaf.qml
        lovelace/LovelaceSensorRing.qml
        lovelace/LayoutGroup.qml
        lovelace/LovelaceFilter.qml
        lovelace/LovelaceLayout.js
        lovelace/Community.js
        lovelace/CommunitySelector.qml
        lovelace/LovelaceTabCache.qml
        lovelace/CommunityEntities.qml
        lovelace/DisplayPreview.qml
        lovelace/LeafCards.js
        lovelace/LovelaceWidget.qml
        lovelace/LovelaceSource.qml
        lovelace/LovelaceInspector.qml
        lovelace/LovelaceEditor.qml
        lovelace/DashboardImport.qml
        lovelace/CardOptions.qml
        lovelace/CardOptionFields.js
        lovelace/Editor.js
        lovelace/DashboardSelection.js
        WidgetCard.qml
        widgets/MissingWidget.qml
        widgets/MonitorControls.qml
        widgets/MonitorInspector.qml
        widgets/MonitorWidget.qml
        widgets/homeassistant/ActionFields.qml
        widgets/homeassistant/ActionFeedback.qml
        widgets/homeassistant/controls/ButtonTile.qml
        widgets/homeassistant/controls/DeviceTile.qml
        widgets/homeassistant/controls/EntityActionControl.qml
        widgets/homeassistant/controls/EntityControls.qml
        widgets/homeassistant/controls/EntityPresentation.js
        widgets/homeassistant/controls/EntityRangeControl.qml
        widgets/homeassistant/controls/EntityValueEditor.qml
        widgets/homeassistant/controls/InputTile.qml
        widgets/homeassistant/controls/LightLevelSlider.qml
        widgets/homeassistant/controls/LightOptions.qml
        widgets/homeassistant/controls/LightTile.qml
        widgets/homeassistant/controls/SelectTile.qml
        widgets/homeassistant/controls/SliderTile.qml
        widgets/homeassistant/controls/ToggleTile.qml
        widgets/homeassistant/details/CalendarTile.qml
        widgets/homeassistant/details/CameraStream.qml
        widgets/homeassistant/details/CameraTile.qml
        widgets/homeassistant/details/DetailView.qml
        widgets/homeassistant/details/ForecastTile.qml
        widgets/homeassistant/details/GroupTile.qml
        widgets/homeassistant/details/HistoryTile.qml
        widgets/homeassistant/details/Graph.js
        widgets/homeassistant/details/GraphSeries.qml
        widgets/homeassistant/details/GraphView.qml
        widgets/homeassistant/details/GraphPlot.qml
        widgets/homeassistant/GraphInspector.qml
        widgets/homeassistant/details/TodoTile.qml
        widgets/homeassistant/EntityBrowserDialog.qml
        widgets/homeassistant/EntityInspector.qml
        widgets/homeassistant/EntityPicker.qml
        widgets/homeassistant/EntitySubscription.qml
        widgets/homeassistant/EntityWidget.qml
        widgets/homeassistant/DeviceFace.qml
        widgets/homeassistant/SingleEntityInspector.qml
        widgets/homeassistant/PageInspector.qml
        widgets/homeassistant/PageWidget.qml
        widgets/homeassistant/PanelLabel.qml
        widgets/homeassistant/ReadingLabel.qml
        widgets/homeassistant/readings/GaugeTile.qml
        widgets/homeassistant/readings/EntityStateTile.qml
        widgets/homeassistant/readings/ValueTile.qml
        widgets/homeassistant/Bindings.js
        widgets/SettingsWidget.qml
        widgets/ProfilesWidget.qml
        widgets/DocumentWidget.qml
        widgets/DocumentInspector.qml
        widgets/ProfileSwitcher.qml
        GraphHUD.qml
        widgets/HUDPerformanceWidget.qml
        contexts/ContextMenu1.qml
        contexts/WidgetCategoryList.qml
        contexts/WidgetContext.qml
        widgets/HomeMarkerWidget.qml
        widgets/JumpLinkWidget.qml
        widgets/GridSettingsWidget.qml
)
target_sources(what_desktop PRIVATE
    ../../src/modules/desktop/DesktopPageViewport.h
    ../../src/modules/desktop/DesktopFrameMeter.h
    ../../src/modules/desktop/DesktopFrameMeter.cpp
    ../../src/modules/desktop/DesktopHistoryPlot.h
    ../../src/modules/desktop/DesktopHistoryPlot.cpp
    ../../src/modules/desktop/DesktopHomeAssistant.h
    ../../src/modules/desktop/DesktopHomeAssistant.cpp
    ../../src/modules/desktop/WhatDesktop.h
    ../../src/modules/desktop/WhatDesktop.cpp
    ../../src/modules/desktop/DesktopArchive.h
    ../../src/modules/desktop/DesktopArchive.cpp
    ../../src/modules/desktop/DesktopLayoutYaml.h
    ../../src/modules/desktop/DesktopLayoutYaml.cpp
    ../../src/modules/desktop/DesktopLovelace.h
    ../../src/modules/desktop/DesktopLovelace.cpp
    ../../src/modules/desktop/DesktopBackend.h
    ../../src/modules/desktop/DesktopBackend.cpp
    ../../src/modules/desktop/DesktopIconLibrary.h
    ../../src/modules/desktop/DesktopIconLibrary.cpp
    ../../src/modules/desktop/DesktopSettingsStore.h
    ../../src/modules/desktop/DesktopSettingsStore.cpp
    ../../src/modules/desktop/DesktopWindowPlacement.h
    ../../src/modules/desktop/DesktopWindowPlacement.cpp
)
target_include_directories(what_desktop PUBLIC ../../src PRIVATE ../../src/modules/desktop)
target_compile_definitions(what_desktop PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(what_desktop PUBLIC Qt6::Quick PRIVATE Qt6::GuiPrivate Qt6::QuickControls2 Qt6::Widgets Qt6::Concurrent what_settings yaml-cpp::yaml-cpp)
if(WIN32)
    add_library(what_documents STATIC ../../src/modules/desktop/DesktopDocuments.cpp
                                      ../../src/modules/desktop/OfficePreview.cpp)
    target_compile_features(what_documents PRIVATE cxx_std_20)
    target_compile_definitions(what_documents PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(what_documents PRIVATE Qt6::Core Qt6::Gui crypt32 windowsapp query)
    target_link_libraries(what_desktop PRIVATE dwmapi comctl32 what_documents)
endif()
qt_add_shaders(what_desktop desktop_shaders
    PREFIX /what/desktop BATCHABLE
    FILES shaders/grid.vert shaders/grid.frag shaders/menu-distortion.frag)
qt_add_resources(what_desktop desktop_mdi
    PREFIX /what/desktop/mdi BASE mdi
    FILES mdi/catalog.json mdi/provenance.json mdi/licenses/Apache-2.0.txt
          mdi/licenses/MIT.txt mdi/licenses/Pictogrammers-LICENSE.txt mdi/licenses/NOTICE.txt)

qt_add_resources(what_desktop desktop_widget_catalogue
    PREFIX /what/desktop/widgets BASE widgets
    FILES widgets/catalog.json)

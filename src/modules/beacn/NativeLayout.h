#pragma once
#include <cstdint>

// BEACN 1.4.2.25 x64. Image-relative addresses shared by the reader and UI-thread
// bridge. Listener destructors and setting IDs changed since 1.4.2.19.
// InstalledFiles checks the executable before use; live objects and callback
// ownership are checked again immediately before each native command.
namespace BeacnLayout {
inline constexpr std::uintptr_t DestroyChoices = 0x1d51b0;
inline constexpr std::uintptr_t AudienceDeviceChanged = 0x2e0250;
inline constexpr std::uintptr_t ListeningDeviceChanged = 0x2e49e0;
inline constexpr std::uintptr_t SelectListeningDevice = 0x2e5d30;
inline constexpr std::uintptr_t LightingSettingChanged = 0x2ec560;
inline constexpr std::uintptr_t SelectTheme = 0x2f1180;
inline constexpr std::uintptr_t SetFaderDisplay = 0x322bc0;
inline constexpr std::uintptr_t ToggleSubmix = 0x328aa0;
inline constexpr std::uintptr_t PreviousPage = 0x32d0a0;
inline constexpr std::uintptr_t NextPage = 0x32d120;
inline constexpr std::uintptr_t DefaultDeviceChanged = 0x351b40;
inline constexpr std::uintptr_t FaderChanged = 0x369350;
inline constexpr std::uintptr_t PersonalMuteChanged = 0x369990;
inline constexpr std::uintptr_t AudienceMuteChanged = 0x369bc0;
inline constexpr std::uintptr_t FaderMuteStateChanged = 0x36aea0;
inline constexpr std::uintptr_t KnobButtonChanged = 0x36d9f0;
inline constexpr std::uintptr_t SystemSettingChanged = 0x373820;
inline constexpr std::uintptr_t ButtonBrightnessChanged = 0x379e30;
inline constexpr std::uintptr_t ScreenBrightnessChanged = 0x379fb0;
inline constexpr std::uintptr_t SelectProfile = 0x3a3f10;
inline constexpr std::uintptr_t ProfileSelectionChanged = 0x3a9030;
inline constexpr std::uintptr_t CreateString = 0x5594c0;
inline constexpr std::uintptr_t DestroyString = 0x559d90;
inline constexpr std::uintptr_t AddComboItem = 0x7c0540;
inline constexpr std::uintptr_t ClearCombo = 0x7d9ff0;
inline constexpr std::uintptr_t SelectComboItem = 0x7da330;
inline constexpr std::uintptr_t ComboText = 0x7da6c0;
inline constexpr std::uintptr_t SetComboText = 0x7da710;
inline constexpr std::uintptr_t SetSliderValue = 0x7e0360;
inline constexpr std::uintptr_t SetSliderRange = 0x7e0410;
inline constexpr std::uintptr_t DimmerTable = 0x15ff390;
inline constexpr std::uintptr_t DefaultResetManagerTable = 0x15ff530;
inline constexpr std::uintptr_t ComboTable = 0x15ffa68;
inline constexpr std::uintptr_t AudienceTable = 0x16003e0;
inline constexpr std::uintptr_t ListeningTable = 0x16015c8;
inline constexpr std::uintptr_t LightingTable = 0x1691338;
inline constexpr std::uintptr_t OsdTable = 0x169a700;
inline constexpr std::uintptr_t ThemeTable = 0x169b1b8;
inline constexpr std::uintptr_t MixerTable = 0x25a0998;
inline constexpr std::uintptr_t AssignmentsTable = 0x25a99a0;
inline constexpr std::uintptr_t FaderTable = 0x25aed40;
inline constexpr std::uintptr_t SystemSettingsTable = 0x25b1d30;
inline constexpr std::uintptr_t SettingsSliderTable = 0x25b36e8;
inline constexpr std::uintptr_t ButtonBrightnessTable = 0x25b3d40;
inline constexpr std::uintptr_t ScreenBrightnessTable = 0x25b4048;
inline constexpr std::uintptr_t SettingsToggleTable = 0x25b6470;
inline constexpr std::uintptr_t SettingsGroupTable = 0x25b67a0;
inline constexpr std::uintptr_t ProfilesTable = 0x25bb468;
inline constexpr std::uintptr_t ProfileRowTable = 0x25bd600;
inline constexpr std::uintptr_t DoubleValueType = 0x277eea0;
inline constexpr std::uintptr_t StringValueType = 0x277f020;
inline constexpr std::uintptr_t ValueSourceTable = 0x278aab0;
inline constexpr std::uintptr_t SliderTable = 0x27c8180;

// These listeners gained a leading destructor in 1.4.2.25. Validate the
// actual callback slot, never slot zero (which would destroy a live component).
inline constexpr std::uintptr_t FaderChangedSlot = 8;
inline constexpr std::uintptr_t PersonalMuteSlot = 16;
inline constexpr std::uintptr_t AudienceMuteSlot = 24;
inline constexpr std::uintptr_t KnobButtonSlot = 16;
inline constexpr std::uintptr_t SettingChangedSlot = 8;
inline constexpr std::uintptr_t ThemeSelectedSlot = 8;
inline constexpr std::uintptr_t ListeningSelectedSlot = 0x50;
inline constexpr std::uintptr_t ProfileSelectedSlot = 0x28;
inline constexpr int AutoResetSetting = 6;
inline constexpr int DimmerSetting = 9;

// Object fields are shared so discovery, readback and command validation agree.
inline constexpr std::uintptr_t Listener = 0xf0;
inline constexpr std::uintptr_t FaderSlider = 0x130;
inline constexpr std::uintptr_t FaderData = 0x138;
inline constexpr std::uintptr_t FaderKnobListener = 0x1c0;
inline constexpr std::uintptr_t MixerData = 0x268;
inline constexpr std::uintptr_t MixerListening = 0x218;
inline constexpr std::uintptr_t MixerAudience = 0x228;
inline constexpr std::uintptr_t MixerPage = 0x5cc;
inline constexpr std::uintptr_t MixerPages = 0x5d0;
inline constexpr std::uintptr_t MixerSubmix = 0xc8;
inline constexpr std::uintptr_t MixerFadersBegin = 0x1e0;
inline constexpr std::uintptr_t MixerFadersEnd = 0x1e8;
inline constexpr std::uintptr_t MixerAssignmentListener = 0x1a0;
inline constexpr std::uintptr_t MixerDevice = 0x2e8;
inline constexpr std::uintptr_t ListeningComboA = 0x1c8;
inline constexpr std::uintptr_t ListeningComboB = 0x1d0;
inline constexpr std::uintptr_t ListeningData = 0x490;
inline constexpr std::uintptr_t ListeningSwitchListener = 0x110;
inline constexpr std::uintptr_t AudienceCombo = 0x138;
inline constexpr std::uintptr_t AudienceData = 0x170;
inline constexpr std::uintptr_t AudienceListener = 0xf8;
inline constexpr std::uintptr_t ProfilesBegin = 0x160;
inline constexpr std::uintptr_t ProfilesEnd = 0x168;
inline constexpr std::uintptr_t ProfileSelected = 0x141;
inline constexpr std::uintptr_t ProfileName = 0x148;
inline constexpr std::uintptr_t ProfileOwner = 0x210;
inline constexpr std::uintptr_t ProfilesListener = 0x118;
inline constexpr std::uintptr_t ComboChoices = 0x230;
inline constexpr std::uintptr_t ComboMenu = 0x158;
inline constexpr std::uintptr_t ComboLabel = 0x1d8;
inline constexpr std::uintptr_t LabelValueSource = 0x1d8;
inline constexpr std::uintptr_t SliderImpl = 0x240;
inline constexpr std::uintptr_t SliderValueSource = 0x50;
inline constexpr std::uintptr_t ValueType = 0x30;
inline constexpr std::uintptr_t ValuePayload = 0x38;
inline constexpr std::uintptr_t AssignmentsOwner = 0x198;
inline constexpr std::uintptr_t SettingsResetManager = 0x1a0;
inline constexpr std::uintptr_t SettingsDefaultsGroup = 0x158;
inline constexpr std::uintptr_t SettingsGroupBegin = 0x138;
inline constexpr std::uintptr_t SettingsGroupEnd = 0x140;
inline constexpr std::uintptr_t SettingId = 0x148;
inline constexpr std::uintptr_t SettingSlider = 0x128;
inline constexpr std::uintptr_t OsdTheme = 0x368;
inline constexpr std::uintptr_t OsdLighting = 0x370;
inline constexpr std::uintptr_t OsdDevice = 0x380;
inline constexpr std::uintptr_t ThemeId = 0x118;
inline constexpr std::uintptr_t ThemeOwner = 0x120;
inline constexpr std::uintptr_t LightingScreen = 0x108;
inline constexpr std::uintptr_t LightingButtons = 0x110;
inline constexpr std::uintptr_t LightingDimmer = 0x118;
inline constexpr std::uintptr_t LightingGroup = 0x128;
inline constexpr std::uintptr_t DimmerSeconds = 0x38;
inline constexpr std::uintptr_t DimmerActive = 0x40;
inline constexpr std::uintptr_t BrightnessSlider = 0x370;
inline constexpr std::uintptr_t AssignmentCombos[] = {0x130, 0x140, 0x158, 0x168};

// BEACN owns the returned strings and allocation. DestroyChoices releases both
// using BEACN's own allocator. There is no debug-iterator proxy in this build.
struct Choices {
    std::uintptr_t begin = 0, end = 0, capacity = 0;

    bool valid() const {
        if (!begin)
            return !end && !capacity;
        return begin % sizeof(std::uintptr_t) == 0 && end >= begin && capacity >= end &&
               (end - begin) % sizeof(std::uintptr_t) == 0 &&
               (capacity - begin) % sizeof(std::uintptr_t) == 0 &&
               (end - begin) / sizeof(std::uintptr_t) <= 128 &&
               (capacity - begin) / sizeof(std::uintptr_t) <= 4096;
    }
};

static_assert(sizeof(Choices) == 3 * sizeof(std::uintptr_t));
} // namespace BeacnLayout

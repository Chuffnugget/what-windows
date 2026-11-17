InputField {
    property string targetId: ""
    property string profileName: ""
    property string editingTarget: ""
    property string editingProfile: ""
    readonly property bool currentTarget: targetId === editingTarget && profileName === editingProfile
    function canCommit(board) {
        // Read the board directly: derived bindings can still hold their old
        // values while a selection change is delivering focus-loss signals.
        return editingTarget.length > 0 && !board.exiting && board.selectedWidgetId === editingTarget && board._activeProfileName === editingProfile;
    }
    onTargetIdChanged: if (activeFocus)
        focus = false
    onProfileNameChanged: if (activeFocus)
        focus = false
    onActiveFocusChanged: {
        if (activeFocus) {
            editingTarget = targetId;
            editingProfile = profileName;
        }
    }
}

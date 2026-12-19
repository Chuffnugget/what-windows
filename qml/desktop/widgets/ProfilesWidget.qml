// qml/widgets/ProfilesWidget.qml
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../controls"

Item {
    id: root
    property bool showHeading: true
    anchors.fill: parent

    property string friendlyName: "Profiles"

    // Provided by WidgetBoard, but we also auto-resolve by walking parents.
    property var board: null
    property bool boardFound: false

    property var profiles: []
    property string selectedProfile: ""
    property string defaultProfile: (backendManager ? backendManager.loadSetting("profile.default", "default").toString() : "default")
    property string activeProfile: (backendManager ? backendManager.loadSetting("profile.current", defaultProfile).toString() : defaultProfile)
    property string profilesDir: (backendManager ? backendManager.profilesDir() : "")

    Connections {
        target: backendManager
        function onTransferResult(message, success) { root.showToast(message, !success); root.refresh(); }
        function onProfilesChanged() { root.refresh(); }
    }
    // Toast / confirmation
    property string toastText: ""
    property bool toastError: false
    property bool toastVisible: false

    function showToast(msg, isErr) {
        toastText = msg;
        toastError = (isErr ? true : false);
        toastVisible = true;
        toastTimer.restart();
    }

    Timer {
        id: toastTimer
        interval: 1800
        repeat: false
        onTriggered: toastVisible = false
    }

    function resolveBoard() {
        if (board) {
            boardFound = true;
            return board;
        }
        var p = parent;
        while (p) {
            if (p.getWidgetsSnapshot !== undefined && p.applyWidgetsSnapshot !== undefined) {
                board = p;
                break;
            }
            p = p.parent;
        }
        boardFound = !!board;
        return board;
    }

    function toFileUrl(p) {
        if (!p || p.length === 0)
            return "";
        let s = p.replace(/\\/g, "/");
        if (s[0] !== "/")
            s = "/" + s;
        return "file://" + s;
    }

    // Capture ALL profile-backed settings (includes new grid appearance keys)
    function captureSettings() {
        return backendManager ? backendManager.currentProfileSettings() : {};
    }

    function refresh() {
        if (!backendManager) {
            console.warn("[ProfilesWidget] refresh: backendManager missing");
            return;
        }

        resolveBoard();
        boardFound = !!board;

        profilesDir = backendManager.profilesDir();

        let p = backendManager.listProfiles();
        if (!p || p.length === 0)
            p = ["default"];

        defaultProfile = backendManager.loadSetting("profile.default", "default").toString();
        activeProfile = backendManager.loadSetting("profile.current", defaultProfile).toString();

        if (p.indexOf(defaultProfile) < 0)
            p.unshift(defaultProfile);
        profiles = p;

        if (!selectedProfile || profiles.indexOf(selectedProfile) < 0)
            selectedProfile = activeProfile;

        nameInput.text = selectedProfile;

        console.log("[ProfilesWidget] refresh profilesDir=", profilesDir, "profiles=", JSON.stringify(profiles), "default=", defaultProfile, "active=", activeProfile, "boardPresent=", (board ? true : false));
    }

    function saveProfile(name) {
        if (!backendManager || !name || (board && board.exiting))
            return;
        resolveBoard();
        const inputName = String(name).trim();
        if (inputName.length === 0) {
            showToast("Name is empty", true);
            return;
        }
        const safeName = backendManager.sanitizeProfileName(inputName);

        const existing = backendManager.listProfiles().indexOf(safeName) >= 0;
        if (existing && (!board || board._applyingProfile || board._activeProfileName !== safeName
                || board.currentProfileName() !== safeName)) {
            showToast(qsTr("Load this profile before saving changes to it."), true);
            return;
        }
        if (board && !board.flushAutoSave())
            return;

        const payload = {
            profile: {
                name: safeName,
                version: 1
            },
            settings: captureSettings(),
            widgets: []
        };

        // If profile exists, "Save" updates its layout/settings.
        // If profile is new, create it EMPTY (no widgets) by design.
        if (existing && board)
            payload.widgets = board.getWidgetsSnapshot();

        console.log("[ProfilesWidget] saveProfile name=", safeName, "existing=", existing, "widgets=", (payload.widgets ? payload.widgets.length : 0), "settingsKeys=", Object.keys(payload.settings).length);

        const ok = backendManager.saveProfile(safeName, payload);
        if (ok) {
            selectedProfile = safeName;
            if (!backendManager.saveSetting("profile.current", safeName)) {
                showToast("Saved, but could not activate: " + safeName, true);
                return;
            }
            activeProfile = safeName;
            showToast(existing ? ("Saved profile: " + safeName) : ("Created empty profile: " + safeName), false);
            refresh();
        } else {
            showToast("Save failed: " + safeName, true);
        }
    }

    function loadProfile(name) {
        if (!backendManager || !name)
            return;
        resolveBoard();

        const inputName = String(name).trim();
        if (inputName.length === 0) {
            showToast("Name is empty", true);
            return;
        }
        const safeName = backendManager.sanitizeProfileName(inputName);

        if (safeName === activeProfile) {
            showToast(qsTr("Already active: %1").arg(safeName), false);
            return;
        }

        console.log("[ProfilesWidget] loadProfile -> set profile.current =", safeName, "hasBoard=", (board ? true : false));

        // Validate profile exists (nice error) but DO NOT apply here.
        // WidgetBoard listens to profile.current and will do the animated transition.
        const data = backendManager.loadProfile(safeName);
        if (!data || (!data.settings && !data.widgets)) {
            showToast("Profile not found/empty: " + safeName, true);
            console.warn("[ProfilesWidget] loadProfile empty data for", safeName, data);
            return;
        }

        if (!backendManager.saveSetting("profile.current", safeName)) {
            showToast("Could not load profile: " + safeName, true);
            return;
        }
        activeProfile = safeName;
        selectedProfile = safeName;
        showToast("Loading profile: " + safeName, false);
        refresh();
    }

    function deleteProfile(name) {
        if (!backendManager || !name)
            return;
        const inputName = String(name).trim();
        if (inputName.length === 0) {
            showToast("Name is empty", true);
            return;
        }
        const safeName = backendManager.sanitizeProfileName(inputName);

        if (safeName === "default") {
            showToast("Cannot delete: default", true);
            return;
        }

        const ok = backendManager.deleteProfile(safeName);
        if (ok) {
            activeProfile = backendManager.loadSetting("profile.current", "default").toString();
            selectedProfile = activeProfile;
            showToast("Deleted profile: " + safeName, false);
            refresh();
        } else {
            showToast("Delete failed: " + safeName, true);
        }
    }

    GridPopup {
        id: confirmDeletion
        objectName: "desktopProfileDeleteConfirmation"
        property string profileName: ""
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(360, parent ? parent.width - 24 : 360)
        padding: Theme.spaceL
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        onOpened: cancelDeletion.forceActiveFocus()
        background: Rectangle {
            color: Theme.surface
            border.color: Theme.outline
            radius: Theme.cornerRadius
        }
        contentItem: ColumnLayout {
            spacing: Theme.spaceM
            Label {
                Layout.fillWidth: true
                text: qsTr("Delete the Desktop profile “%1” and its layout?").arg(confirmDeletion.profileName)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.ink
                font.family: Theme.fontFamily
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                QuietButton {
                    id: cancelDeletion
                    objectName: "desktopCancelProfileDelete"
                    text: qsTr("Cancel")
                    onClicked: confirmDeletion.close()
                }
                ActionButton {
                    objectName: "desktopConfirmProfileDelete"
                    text: qsTr("Delete profile")
                    enabled: !backendManager.transferBusy && root.profiles.includes(confirmDeletion.profileName)
                    onClicked: {
                        confirmDeletion.close()
                        root.deleteProfile(confirmDeletion.profileName)
                    }
                }
            }
        }
    }

    GridPopup {
        id: confirmLovelaceExport
        property string profileName: ""
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(420, parent ? parent.width - 24 : 420)
        padding: Theme.spaceL
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        background: Rectangle {
            color: Theme.surface
            border.color: Theme.outline
            radius: Theme.cornerRadius
        }
        contentItem: ColumnLayout {
            spacing: Theme.spaceM
            Label {
                Layout.fillWidth: true
                color: Theme.ink
                font.family: Theme.fontFamily
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: qsTr("Export “%1” with its complete Lovelace YAML? This includes any private URLs, text and action parameters you pasted. Review these before sharing the file.").arg(confirmLovelaceExport.profileName)
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                QuietButton { text: qsTr("Cancel"); onClicked: confirmLovelaceExport.close() }
                ActionButton {
                    text: qsTr("Export with YAML")
                    onClicked: {
                        confirmLovelaceExport.close();
                        backendManager.exportProfile(confirmLovelaceExport.profileName);
                    }
                }
            }
        }
    }

    function makeDefault(name) {
        if (!backendManager || !name)
            return;
        const inputName = String(name).trim();
        if (inputName.length === 0) {
            showToast("Name is empty", true);
            return;
        }
        const safeName = backendManager.sanitizeProfileName(inputName);

        if (!backendManager.saveSetting("profile.default", safeName)) {
            showToast("Could not change default profile", true);
            return;
        }
        defaultProfile = safeName;
        showToast("Default set: " + safeName, false);
        refresh();
    }

    Component.onCompleted: {
        console.log("[ProfilesWidget] onCompleted (before resolve) boardPresent=", (board ? true : false));
        refresh();
    }

    // ---- Shared WHAT button ----
    Component {
        id: lightButtonComp
        ActionButton {}
    }

    // ---- Scrollable content ----
    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: col.implicitHeight + 20

        Column {
            id: col
            x: 10
            y: 10
            width: Math.max(0, flick.width - 20)
            spacing: 12

            // Header
            Column {
                width: parent.width
                spacing: 4

                Text {
                    font.family: Theme.fontFamily
                    visible: root.showHeading
                    text: "Profiles"
                    color: Theme.ink
                    font.pixelSize: Theme.fontSection
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                Text {
                    font.family: Theme.fontFamily
                    width: parent.width
                    text: "Active: " + activeProfile + (defaultProfile === activeProfile ? " · default" : "")
                    color: Theme.muted
                    font.pixelSize: Theme.fontCaption
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.separator
            }

            // Folder section
            Column {
                width: parent.width
                spacing: 10

                Text {
                    font.family: Theme.fontFamily
                    text: "Folder"
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                Row {
                    width: parent.width
                    spacing: 8

                    InputField {
                        id: dirInput
                        width: Math.max(0, parent.width - copyBtn.width - openBtn.width - 16)
                        height: Theme.controlHeight
                        readOnly: true
                        text: profilesDir
                        clip: true
                        placeholderText: "(unknown)"
                    }

                    Loader {
                        id: copyBtn
                        sourceComponent: lightButtonComp
                        onLoaded: {
                            item.text = "Copy";
                            item.enabled = Qt.binding(function () {
                                return dirInput.text.length > 0;
                            });
                            item.clicked.connect(function () {
                                dirInput.selectAll();
                                dirInput.copy();
                                dirInput.deselect();
                                showToast("Copied folder path", false);
                            });
                        }
                    }

                    Loader {
                        id: openBtn
                        sourceComponent: lightButtonComp
                        onLoaded: {
                            item.text = "Open";
                            item.enabled = Qt.binding(function () {
                                return dirInput.text.length > 0;
                            });
                            item.clicked.connect(function () {
                                Qt.openUrlExternally(toFileUrl(dirInput.text));
                            });
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 8

                    Loader {
                        sourceComponent: lightButtonComp
                        onLoaded: {
                            item.text = "Refresh";
                            item.enabled = Qt.binding(function () {
                                return !!backendManager;
                            });
                            item.clicked.connect(function () {
                                refresh();
                            });
                        }
                    }


                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.separator
            }

            // Profile list
            Column {
                width: parent.width
                spacing: 10

                Text {
                    font.family: Theme.fontFamily
                    text: "Choose"
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }
                Text {
                    font.family: Theme.fontFamily
                    text: qsTr("Load the selected profile to edit it. Save updates the open profile.")
                    color: Theme.muted
                    font.pixelSize: Theme.fontSmall
                    width: parent.width
                    wrapMode: Text.WordWrap
                }

                ListView {
                    id: list
                    width: parent.width
                    height: Math.min(240, contentHeight + 2)
                    clip: true
                    model: profiles
                    spacing: 6
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Rectangle {
                        width: list.width
                        height: 40
                        radius: Theme.cornerRadius
                        antialiasing: false

                        readonly property bool selected: (modelData === selectedProfile)
                        readonly property bool isActive: (modelData === activeProfile)
                        readonly property bool isDefault: (modelData === defaultProfile)

                        color: selected ? Theme.selected : Theme.inset
                        border.width: 1
                        border.color: selected ? Theme.outline : Theme.separator

                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 10

                            Rectangle {
                                width: 8
                                height: 8
                                radius: 4
                                anchors.verticalCenter: parent.verticalCenter
                                color: isActive ? Theme.secondary : Theme.outline
                            }

                            Text {
                                font.family: Theme.fontFamily
                                text: modelData
                                color: Theme.ink
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                width: Math.max(0, parent.width - 190)
                                anchors.verticalCenter: parent.verticalCenter
                            }

                            Item {
                                width: 1
                                height: 1
                            }

                            // DEFAULT chip
                            Rectangle {
                                visible: isDefault
                                radius: Theme.cornerRadius
                                height: 18
                                width: 64
                                color: Theme.button
                                border.width: 1
                                border.color: Theme.outline
                                anchors.verticalCenter: parent.verticalCenter

                                Text {
                                    font.family: Theme.fontFamily
                                    anchors.centerIn: parent
                                    text: "DEFAULT"
                                    color: Theme.secondary
                                    font.pixelSize: Theme.fontLabel
                                    font.weight: Font.DemiBold
                                }
                            }

                            // ACTIVE chip
                            Rectangle {
                                visible: isActive
                                radius: Theme.cornerRadius
                                height: 18
                                width: 52
                                color: Theme.button
                                border.width: 1
                                border.color: Theme.outline
                                anchors.verticalCenter: parent.verticalCenter

                                Text {
                                    font.family: Theme.fontFamily
                                    anchors.centerIn: parent
                                    text: "ACTIVE"
                                    color: Theme.secondary
                                    font.pixelSize: Theme.fontLabel
                                    font.weight: Font.DemiBold
                                }
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                selectedProfile = modelData;
                                nameInput.text = modelData;
                            }
                        }
                    }
                }
            }

            // Name field
            Column {
                width: parent.width
                spacing: 8

                Text {
                    font.family: Theme.fontFamily
                    text: "Name"
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                InputField {
                    id: nameInput
                    objectName: "desktopProfileName"
                    maximumLength: backendManager.maximumProfileNameLength
                    width: parent.width
                    height: Theme.controlHeight
                    text: selectedProfile
                    clip: true
                    placeholderText: "profile name"
                }
            }

            Flow {
                width: parent.width
                spacing: 8
                enabled: !backendManager.transferBusy
                QuietButton {
                    objectName: "desktopDuplicateProfile"
                    text: qsTr("Duplicate")
                    onClicked: {
                        if (board && !board.flushAutoSave()) return;
                        backendManager.duplicateProfile(selectedProfile, nameInput.text, false);
                    }
                }
                QuietButton {
                    objectName: "desktopRenameProfile"
                    enabled: root.selectedProfile !== "default"
                    ToolTip.text: qsTr("The built-in default profile can be duplicated; other profiles can be renamed.")
                    text: qsTr("Rename")
                    onClicked: {
                        if (board && !board.flushAutoSave()) return;
                        backendManager.duplicateProfile(selectedProfile, nameInput.text, true);
                    }
                }
                QuietButton {
                    text: qsTr("Export Profile")
                    onClicked: {
                        if (board && !board.flushAutoSave()) return;
                        const profile = backendManager.loadProfile(selectedProfile);
                        if (profile.widgets?.some(w => w.settings?.lovelaceYaml)) {
                            confirmLovelaceExport.profileName = selectedProfile;
                            confirmLovelaceExport.open();
                        } else backendManager.exportProfile(selectedProfile);
                    }
                }
                QuietButton {
                    text: qsTr("Import Profile")
                    onClicked: backendManager.importProfile()
                }
                QuietButton {
                    visible: !!root.board?.profileReady
                    text: qsTr("Import Lovelace YAML")
                    onClicked: root.board.openLovelace("import")
                }
            }
            Text {
                width: parent.width
                text: qsTr("For Rename or Duplicate, enter a new name above. Exports include any pasted Lovelace YAML. Check it for private text, URLs and service data before sharing. WHAT’s full configuration export includes every Desktop profile.")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                color: Theme.muted
                wrapMode: Text.WordWrap
            }
            // Actions
            Column {
                width: parent.width
                spacing: 10

                Text {
                    font.family: Theme.fontFamily
                    text: "Actions"
                    color: Theme.secondary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                Flow {
                    width: parent.width
                    spacing: 8

                    Loader {
                        sourceComponent: lightButtonComp
                        onLoaded: {
                            item.objectName = "loadProfileButton";
                            item.text = qsTr("Load");
                            item.enabled = Qt.binding(() => !!backendManager && nameInput.text.trim().length > 0
                                && backendManager.sanitizeProfileName(nameInput.text) !== root.activeProfile);
                            item.clicked.connect(function () {
                                loadProfile(nameInput.text);
                            });
                        }
                    }

                    Loader {
                        sourceComponent: lightButtonComp
                        onLoaded: {
                            item.objectName = "desktopSaveProfile";
                            item.text = Qt.binding(() => root.profiles.indexOf(backendManager.sanitizeProfileName(nameInput.text)) >= 0 ? qsTr("Save") : qsTr("New Profile"));
                            item.enabled = Qt.binding(function () {
                                if (!backendManager || !nameInput.text.trim().length) return false;
                                const name = backendManager.sanitizeProfileName(nameInput.text);
                                return !root.profiles.includes(name) || (name === root.activeProfile
                                    && !!root.board && !root.board.exiting && !root.board._applyingProfile
                                    && root.board._activeProfileName === name);
                            });
                            item.clicked.connect(function () {
                                saveProfile(nameInput.text);
                            });
                        }
                    }

                    Loader {
                        sourceComponent: lightButtonComp
                        onLoaded: {
                            item.text = "Make default";
                            item.enabled = Qt.binding(function () {
                                return !!backendManager && nameInput.text.trim().length > 0;
                            });
                            item.clicked.connect(function () {
                                makeDefault(nameInput.text);
                            });
                        }
                    }

                    Loader {
                        sourceComponent: lightButtonComp
                        onLoaded: {
                            item.objectName = "desktopDeleteProfile";
                            item.text = qsTr("Delete");
                            item.enabled = Qt.binding(() => !backendManager.transferBusy
                                && root.selectedProfile !== "default" && root.profiles.includes(root.selectedProfile));
                            item.clicked.connect(function () {
                                confirmDeletion.profileName = root.selectedProfile;
                                confirmDeletion.open();
                            });
                        }
                    }
                }

                Text {
                    font.family: Theme.fontFamily
                    visible: !boardFound
                    width: parent.width
                    text: qsTr("Open the Desktop canvas to save its layout.")
                    color: Theme.muted
                    font.pixelSize: Theme.fontSmall
                    wrapMode: Text.WordWrap
                }
            }

            Item {
                width: 1
                height: 6
            }
        }
    }

    // Toast overlay (non-scrolling)
    Rectangle {
        id: toast
        z: 9999
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        radius: Theme.cornerRadius
        color: toastError ? Theme.errorSurface : Theme.selected
        border.width: 1
        border.color: toastError ? Theme.errorOutline : Theme.outline
        opacity: toastVisible ? 1.0 : 0.0
        visible: opacity > 0.0

        Behavior on opacity {
            NumberAnimation {
                duration: 140
            }
        }

        Text {
            font.family: Theme.fontFamily
            text: toastText
            color: Theme.ink
            font.pixelSize: Theme.fontCaption
            anchors.margins: 10
            anchors.fill: parent
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
        }

        implicitWidth: Math.min(parent.width - 20, toastText.length > 0 ? (toastText.length * 7 + 40) : 220)
        implicitHeight: 34
        width: implicitWidth
        height: implicitHeight
    }
}

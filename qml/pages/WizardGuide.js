.pragma library

function label(key) {
    const names = { beacn: "BEACN", wallpaper: "Wallpaper Engine", hwinfo: "HWiNFO",
        coretemp: "Core Temp", nvidia: "NVIDIA", icue: "Corsair iCUE", haweb: "Home Assistant Web",
        desktop: "WHAT Desktop", custom: qsTr("Custom sensors and commands"), windows: "Windows",
        network: qsTr("PC connectivity"), obs: "OBS Studio", flux: "f.lux", voicemeeter: "Voicemeeter",
        update_restart: qsTr("Windows Update restart status") }
    return names[key] || key
}

function moduleProbe(controller, key) {
    const detected = controller.wizardScanning ? {} : (controller.wizardDiscovery[key] || {})
    if (key === "beacn") {
        const state = controller.beacn
        const files = state.installation || {}
        // The scan checks standard locations. A selected executable can have
        // a different interface, even when the default app is running.
        if (state.exe_override || files.appVersion || state.audio_mode)
            return { version: files.appVersion || "", installed: !!files.appVersion,
                     audioMode: !!(files.audioMode || state.audio_mode),
                     checking: !!state.discovering, running: !state.exe_override && !!detected.running }
    }
    if (key === "icue") {
        const info = controller.info
        if (info.icueEnabled) {
            if (!info.icueDirectEnabled && !info.icueAutomationEnabled)
                return Object.assign({}, detected, { unconfigured: true })
            if (info.icueDirectEnabled && info.icueAutomationEnabled
                    && !!info.icueConnected !== !!info.icueAutomationConnected)
                return Object.assign({}, detected, { missingFeature: info.icueConnected ? "automation" : "direct" })
        }
    }
    return detected
}

function instructions(key, probe, connected) {
    if (key === "icue") {
        if (probe.unconfigured)
            return qsTr("Choose Direct RGB Control or Profiles & Device Controls below, or switch iCUE off.")
        if (probe.missingFeature === "automation")
            return qsTr("Direct RGB Control is connected. Check the status of Profiles & Device Controls below.")
        if (probe.missingFeature === "direct")
            return qsTr("Profiles & Device Controls is connected. Allow WHAT in iCUE’s SDK settings for Direct RGB Control.")
    }
    if (key === "beacn" && probe.audioMode)
        return qsTr("Do you want Windows audio controls and saved mixer readings? Keep BEACN running for profile updates. App-only controls are unavailable on this version.")
    if (connected && !["windows", "custom", "desktop", "haweb", "network"].includes(key))
        return qsTr("WHAT is receiving data. Keep your settings or adjust them below.")
    switch (key) {
    case "hwinfo":
        return probe.sharing ? qsTr("WHAT detected shared memory but has no current readings. Check that HWiNFO Sensors is updating and the module is enabled below.")
            : qsTr("Do you use HWiNFO? Start Sensors and turn on Shared Memory Support in HWiNFO settings. Choose your licence edition below.")
    case "coretemp":
        if (probe.sharing)
            return qsTr("WHAT detected shared memory but has no current readings. Check that the module is enabled and review its status below.")
        return qsTr("Do you use Core Temp instead of HWiNFO? Start Core Temp and enable its shared memory interface. One CPU monitor is usually enough.")
    case "obs":
        return (probe.server === false ? qsTr("The WebSocket server is off. ") : "")
            + qsTr("Open OBS → Tools → WebSocket Server Settings. Enable the server and check the port below.")
            + (probe.auth === false ? "" : qsTr(" Enter the password shown by OBS if you haven’t saved it in WHAT."))
    case "beacn":
        return qsTr("Do you use a BEACN mixer or microphone? Open BEACN, connect the device and check the detected app and driver below. You can choose a custom location.")
    case "wallpaper":
        return qsTr("Do you use Wallpaper Engine? Run it from Steam or choose the executable below if it’s in a different library.")
    case "voicemeeter":
        return qsTr("Open the Voicemeeter edition you use on this PC. WHAT connects to the running mixer through its Remote API.")
    case "icue":
        return qsTr("Do you want device readings or lighting control? Open iCUE, allow the SDK in its settings and choose the features below.")
    case "nvidia":
        return qsTr("Do you have an NVIDIA graphics card? Enable this module to check the installed driver for GPU readings.")
    case "flux":
        return qsTr("Do you use f.lux? Enable the module, then copy its local URL into the f.lux home lighting settings to start receiving changes.")
    case "haweb":
        return qsTr("Which dashboard do you want to open inside WHAT? Check the address and sign in through the embedded browser.")
    case "windows":
        return qsTr("Which parts of Windows should WHAT monitor? Choose sources below. You’ll choose readings to share on the Sensors step.")
    case "network":
        return qsTr("Check this PC’s connectivity. Choose a host below if you also want to measure latency or DNS response time.")
    case "custom":
        return qsTr("Do you have your own readings or saved commands? Create definitions below and decide which permissions they need.")
    case "desktop":
        return qsTr("Build a personal desktop with widgets for local readings, Home Assistant, files and shortcuts.")
    case "update_restart":
        return qsTr("Would you like WHAT to check when Windows needs to restart?")
    default:
        return ""
    }
}

function waiting(key) {
    switch (key) {
    case "desktop": return qsTr("Use the widget picker on your desktop to display readings from any connected source.")
    case "haweb": return qsTr("This module opens your dashboard and has no separate sensors to share.")
    case "wallpaper": return qsTr("Wallpaper controls and sharing permissions are available in the module settings.")
    case "custom": return qsTr("Create a numeric sensor in Custom sensors and commands to see it here.")
    case "hwinfo": return qsTr("Open HWiNFO Sensors and enable Shared Memory Support. CPU and GPU temperatures, load and RAM usage will appear here.")
    case "icue": return qsTr("Allow SDK access in iCUE and connect a supported device to see readings here.")
    default: return qsTr("Waiting for readings. Check the module settings or choose sensors later.")
    }
}

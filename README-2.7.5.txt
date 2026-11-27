MiniDock 2.7.5 - Windows x64 source package
============================================

Base: MiniDock 2.6.6 source supplied for the control-center upgrade.
Version metadata: 2.7.5.0.

2.7.5 control-center work
-------------------------
- Reworked the existing native popup content while retaining PopRun / PopProc,
  the existing layered-window lifecycle, animation, backdrop and close handling.
- Shared control-center renderer and interaction path remain used by the Dock
  widget and the top status-bar entry point.
- Four equal-size primary tiles: Wi-Fi, Bluetooth, dark mode and location.
- Two independent slider cards: system volume and power-plan display brightness.
- Eight circular shortcuts: mute, notifications (safe Settings fallback),
  mobile hotspot (Settings fallback), touchpad (Settings fallback), screenshot,
  voice typing, airplane-mode settings and display settings.
- Wi-Fi software-radio toggle uses the Windows Native Wi-Fi API. The right-side
  affordance opens Windows Wi-Fi settings for network selection and connection.
- Bluetooth, location, notifications, hotspot, touchpad and airplane mode use
  the native Settings page fallback where a reliable cross-version direct radio
  control implementation is not included in this build.
- Screenshot and voice typing invoke Windows keyboard shortcuts (Win+Shift+S,
  Win+H). Volume and mute use the existing Core Audio endpoint interface.
- Brightness uses the active Windows power scheme when that control is exposed;
  unsupported systems fall back to Display Settings when the brightness slider
  is used.

Compatibility / verification notes
----------------------------------
- No WebView, .NET, or additional managed runtime was introduced.
- The existing non-control-center features were not intentionally refactored.
- The source package has not been compiled or exercised on Windows in this
  environment. Build with build.bat using the project's x64 MinGW-w64 toolchain.
- Wi-Fi radio control requires a WLAN-capable adapter and a functioning WLAN
  AutoConfig service. OEM policy, hardware radio switches and driver behavior
  may prevent software toggling.
- Bluetooth direct radio toggling and device enumeration are not implemented
  here; the Bluetooth tile intentionally opens Windows Bluetooth Settings.
- Location and DND use Windows Settings rather than claiming an unsupported
  direct toggle. Hardware-specific availability varies by Windows edition.

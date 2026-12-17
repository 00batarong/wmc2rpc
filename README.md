# wmc2rpc

`wmc2rpc` bridges Windows Media Center playback information to Discord Rich Presence. A hosted Media Center add-in reports transport state, position, and media metadata to the native bridge over a local named pipe; window-caption and UI Automation data are best-effort fallbacks.

## Use

Keep the Discord desktop client running and start `wmc2rpc.exe`; it runs without a console window by default. Pass `-console` to show diagnostic output (for example, `wmc2rpc.exe -console --help`). The default Discord application ID is `1582784267132477572`; override it with `--client-id <application-id>` or `WMC2RPC_CLIENT_ID`.

The bridge checks Media Center every second and refreshes elapsed-time presence updates every 7.5 seconds. Generic or empty snapshots keep the last known media activity for up to 15 seconds to prevent brief detector gaps from flashing back to a generic title. On startup, a Windows notification-area message reminds you where to find the tray icon. Its menu can open Media Center normally, open it with the add-in suppressed for that launch, or close the bridge.

Audio presence shows the song title and artist on separate lines. While a track is playing and Media Center supplies both its position and duration, Discord gets a live progress bar; video appears as **Watching**. The activity heading comes from the registered application name and cannot be changed through this legacy IPC bridge; set the application's name in Discord's developer settings if you want it to read **Listening to YouTube**. The large image remains the configured playback-status asset because the add-in does not currently provide per-track artwork. The Discord application secret is not used by local Rich Presence IPC.

## Build

Configure and build with CMake on Windows:

```powershell
cmake -S . -B cmake-build-debug
cmake --build cmake-build-debug --config Debug
```

Run the activity regression test directly or through CTest:

```powershell
& '.\cmake-build-debug\media_center_activity_tests.exe'
ctest --test-dir cmake-build-debug -R media_center_activity_tests --output-on-failure
```

## Inno Setup installer

Build the installer with Inno Setup Compiler (`ISCC.exe`):

```powershell
& '.\installer\build-installer.ps1' -BridgePath '.\cmake-build-debug\wmc2rpc.exe'
```

The output is `dist\wmc2rpc-setup.exe`. The complete classic-style setup wizard is implemented in Inno Setup. It includes the required bridge and Media Center add-in, install-scope selection, Media Center detection in `%WINDIR%\ehome` and `%ProgramFiles(x86)%\ehome`, the optional bundled Media Center MSI when no installation is found, and a GitHub releases link for updates. When an existing installation is detected, setup offers a clean reinstall that unregisters and removes the old Media Center add-in, uninstalls the existing bridge, and installs both components again; declining performs an in-place update and still refreshes the add-in registration.

The builder expects `wmcsetup-x64.msi` and `wmc2rpc-icon.ico` in the current user's Downloads folder by default. Override these inputs with `-MediaCenterMsiPath`, `-IconPath`, and `-AddInPath`; for MinGW, pass `-RuntimeDirectory` if the builder cannot infer the compiler runtime.

Choose current-user or all-users installation in the setup's install-mode page. All-users mode requires administrator rights and explicit confirmation before registering or unregistering the Media Center add-in machine-wide (which may change `HKLM`). A detected machine-wide installation must be handled in all-users mode. The default current-user mode still requests elevation to copy and register the add-in in Media Center's installation folder.

If current-user setup finds the add-in already registered, it keeps that registration and continues after updating the DLL; it does not attempt machine-wide removal or registration. A duplicate during an all-users install remains an error for manual resolution.

## Windows 7 Media Center add-in

The add-in runs inside Media Center because `MediaExperience` is not available to an unrelated process. Build against the `Microsoft.MediaCenter.dll` from the target Windows 7 installation; the project targets .NET Framework 3.5 by default:

```powershell
dotnet build mediacenter_addin\wmc2rpc.MediaCenterAddIn.csproj -c Release -p:MediaCenterAssemblyPath="C:\Windows\ehome\Microsoft.MediaCenter.dll"
```

For other Media Center versions, set `MediaCenterAssemblyPath` to that installation's assembly. Confirm the add-in's framework target matches the Media Center host before packaging; a .NET 4.8 compatibility build is not guaranteed to load in Windows 7 Media Center.

The add-in reads `MediaExperience.Transport.PlayState` and playback position, then uses `TrackTitle`, `TrackArtist`, and `TrackDuration` metadata when exposed by the current media context. Missing labels and metadata remain dependent on what Media Center provides.

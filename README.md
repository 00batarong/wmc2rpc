# wmc2rpc

`wmc2rpc` is a Windows Media Center to Discord Rich Presence bridge. It reads playback state, position, and media metadata from a Windows Media Center background add-in when available, falls back to the `ehshell.exe` window and accessible UI Automation labels, publishes the activity, and clears it when Media Center closes.

## Setup

1. The bridge defaults to application ID `1582784267132477572`. To use another application, create one in the [Discord Developer Portal](https://discord.com/developers/applications) and copy its Application ID.
2. Keep the Discord desktop client running and start the bridge. Without the Media Center add-in, the bridge uses best-effort window-caption and UI Automation detection.
3. Optionally override the default Application ID:

   ```text
   wmc2rpc.exe --client-id YOUR_APPLICATION_ID
   ```

   Alternatively, set `WMC2RPC_CLIENT_ID` to override the default.

The bridge reconnects to Discord, checks Media Center every second, and refreshes elapsed playback time every second. It runs in the notification area; use its icon to open Media Center normally, open it with the wmc2rpc add-in suppressed for that launch, or close the bridge.

### Inno Setup wizard

Build the bridge, then compile the installer with Inno Setup Compiler (`ISCC.exe`):

```powershell
.\installer\build-installer.ps1 -BridgePath .\cmake-build-debug\wmc2rpc.exe
```

The installer is written to `dist\wmc2rpc-setup.exe`. Inno Setup handles the self-extracting package, then starts the existing options wizard from its temporary payload. The default build packages `wmcsetup-x64.msi` and `wmc2rpc-icon.ico` from your Downloads folder, along with the required bridge and Media Center add-in. Pass `-MediaCenterMsiPath`, `-IconPath`, and `-AddInPath` to use files at other locations. For MinGW builds, the script reads the compiler path from `CMakeCache.txt` and includes the runtime DLLs; pass `-RuntimeDirectory` if necessary.

The wizard's **Options** tab scans `%WINDIR%\ehome` and `%ProgramFiles(x86)%\ehome` for Media Center before enabling the bundled MSI option. The MSI runs only when Media Center is not detected, and requests administrator approval. The add-in is required and also requests elevation to copy into Media Center's installation folder; by default it registers for the current user. Selecting **Install for all users** installs the bridge in Program Files and uses `RegisterMCEApp.exe /allusers`; confirm the separate machine-wide registration warning before approving elevation, since that registration can modify `HKLM`. The tray icon and Start Menu shortcut are installed alongside the bridge.

For a Windows 7 package, first build the add-in against that machine's Media Center assembly and pass the resulting .NET 3.5 DLL explicitly:

```powershell
dotnet build mediacenter_addin\wmc2rpc.MediaCenterAddIn.csproj -c Release -p:WmcTargetFramework=net35 -p:MediaCenterAssemblyPath="C:\Program Files (x86)\ehome\Microsoft.MediaCenter.dll"
.\installer\build-installer.ps1 -BridgePath .\build\wmc2rpc.exe -AddInPath .\mediacenter_addin\bin\Release\net35\wmc2rpc.MediaCenterAddIn.dll
```

## Windows 7 Media Center add-in

The add-in runs inside Media Center because `MediaExperience` is not available to an unrelated process. Build it against the `Microsoft.MediaCenter.dll` from the target Windows 7 installation; Windows Media Center is commonly under `%WINDIR%\ehome`, but use the actual path on your system:

```text
dotnet build mediacenter_addin\wmc2rpc.MediaCenterAddIn.csproj -c Release -p:MediaCenterAssemblyPath="C:\Program Files (x86)\ehome\Microsoft.MediaCenter.dll"
```

The project targets .NET Framework 3.5 by default. Copy `mediacenter_addin\bin\Release\net35\wmc2rpc.MediaCenterAddIn.dll` into the Media Center installation directory, then register `mediacenter_addin\wmc2rpc.MediaCenterAddIn.registration.xml` from an elevated prompt using that installation's `RegisterMCEApp.exe`:

```text
"C:\Program Files (x86)\ehome\RegisterMCEApp.exe" /allusers mediacenter_addin\wmc2rpc.MediaCenterAddIn.registration.xml
```

Start `wmc2rpc.exe` and then Windows Media Center. The hosted add-in sends snapshots to the bridge over a local named pipe; it does not connect to Discord itself. If the `Microsoft.MediaCenter.dll` reference path differs, override `MediaCenterAssemblyPath` with the target machine's file.

## Build

Configure and build with CMake 3.20 or newer and a C++20 Windows toolchain:

```text
cmake -S . -B build
cmake --build build
```

Run the named-pipe protocol checks with `ctest --test-dir build --output-on-failure`.

Run the add-in metadata mapping checks:

```text
dotnet run --project tests\mediacenter_addin_metadata_tests.csproj --configuration Release
```

## Notes

- The bridge reads the Media Center add-in snapshot, window caption, and accessible UI Automation labels. When those sources expose them, it detects playback status, audio title/artist, and elapsed/total time; audio appears as **Listening to** and video as **Watching**. Elapsed-time activity updates are throttled to one second.
- Status images use the `status_idle`, `status_paused`, `status_playing`, `status_recording`, and `status_stopped` asset keys shown in the Discord application's Rich Presence assets. The selected key must exist in that application.
- The hosted add-in uses `MediaCenterEnvironment.MediaExperience.Transport.PlayState` and position, and reads music metadata from `MediaExperience.MediaMetadata` using `TrackTitle`, `TrackArtist`, and `TrackDuration` (seconds). `MediaExperience.MediaType` identifies audio and radio; metadata can still be absent depending on the current media context. After rebuilding the add-in, copy the updated DLL into the Media Center installation and restart Media Center. The add-in and bridge must run as the same Windows user. The Discord application secret is not used by Rich Presence IPC.
- This build targets Windows only and uses Discord's local IPC pipe; it does not connect to Discord over the network.
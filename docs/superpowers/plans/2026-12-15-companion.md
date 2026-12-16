# Desk Buddy Windows Companion Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Windows tray app that pairs with Desk Buddy over Wi-Fi (USB fallback), streams PC stats and media, runs launcher/media commands, signs in to Bambu for the board, pushes firmware updates, and ships via GitHub Releases.

**Architecture:** `DeskBuddy.Protocol` (net8.0, platform-neutral, tested on Linux and Windows) mirrors protocol v1. `DeskBuddy.Core` (net8.0) holds connection, pairing, Bambu login, config, update logic behind interfaces. `DeskBuddy.Companion` (net8.0-windows, WinForms) provides the Windows implementations (LibreHardwareMonitor, SMTC, Core Audio, icon extraction, DPAPI, tray). Hardware/OS pieces are interfaces with fakes for tests.

**Tech Stack:** .NET 8, WinForms, LibreHardwareMonitorLib, `Microsoft.Windows.SDK.NET` (SMTC via `net8.0-windows10.0.19041.0`), NAudio (Core Audio volume), Makaretu.Dns.Multicast (mDNS), System.IO.Ports, xUnit, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-15-desk-buddy-design.md` · **Protocol:** `docs/protocol.md` (written in firmware plan Task 7 — source of truth for message shapes).

## Global Constraints

- Single self-contained `DeskBuddy.exe` (win-x64, `PublishSingleFile`), runs as normal user, starts with Windows via `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, installs itself to `%LOCALAPPDATA%\DeskBuddy`.
- Stats sent at 1 Hz; CPU temperature optional (needs admin + PawnIO); missing → `cpu_temp` omitted (board shows "—").
- Media: prefer the Spotify SMTC session, else current session. Art resized to 96×96 RGB565.
- Up to 6 launchers (name, exe path or URI, args); icons 48×48 RGB565. Launch only configured entries, by slot.
- Bambu: password never stored; tokens in DPAPI (CurrentUser) store; refresh before expiry; region global default, China selectable.
- Follows Windows light/dark theme; standard WinForms controls and Windows conventions in the settings window.
- No personal data in the repo; config at `%LOCALAPPDATA%\DeskBuddy\config.json` (secrets in a separate DPAPI blob).
- Local dev box has no .NET: install SDK user-locally with `dotnet-install.sh --channel 8.0 --install-dir ~/.dotnet` to run Protocol/Core tests on Linux; the Windows project builds on Linux with `EnableWindowsTargeting=true` but is only verified on the gaming PC.

## Review Focus

1. **Board unreachable at startup / after sleep** (PC wakes, board on another subnet, mDNS blocked by Windows firewall): companion retries quietly, tray icon shows status, settings offers manual address; no error dialogs. → Task 2 reconnect test.
2. **No media session or non-Spotify session** (browser video playing, Spotify closed): sends `playing:false` + empty title or the other app's session; commands go to that session or no-op. → Task 4 tests.
3. **Launcher target missing** (app uninstalled, path moved): slot shows on board, launch fails gracefully with a tray notification, no crash. → Task 5 test.
4. **Bambu account with email code, wrong code, expired token, or 2FA**: each path ends in a clear message and a retry, never a hang. → Task 6 tests.
5. **Firmware push interrupted** (board reboots mid-OTA, Wi-Fi blip): companion reports failure, board stays on old firmware, retry works. → Task 8 test.

---

## File Structure

```
companion/
  DeskBuddy.sln
  src/DeskBuddy.Protocol/   Messages.cs, Codec.cs, Frames.cs, Pairing.cs
  src/DeskBuddy.Core/       BoardConnection.cs, ITransport.cs, WsTransport.cs, SerialTransport.cs,
                            Discovery.cs, IStatsSource.cs, IMediaSource.cs, ILauncher.cs,
                            Bambu/BambuAuth.cs, Bambu/ITokenStore.cs, Config.cs, Updater.cs, OtaPusher.cs,
                            Engine.cs (wires sources → connection, commands → handlers)
  src/DeskBuddy.Companion/  Program.cs, TrayApp.cs, SettingsForm.cs, Install.cs,
                            Windows/LhmStatsSource.cs, Windows/SmtcMediaSource.cs, Windows/ProcessLauncher.cs,
                            Windows/IconExtractor.cs, Windows/DpapiTokenStore.cs
  tests/DeskBuddy.Protocol.Tests/, tests/DeskBuddy.Core.Tests/
.github/workflows/build.yml, .github/workflows/release.yml
web-flasher/index.html, web-flasher/manifest.json
```

---

### Task 1: Solution scaffold and protocol library

**Files:**
- Create: `companion/DeskBuddy.sln`, `src/DeskBuddy.Protocol/*`, `tests/DeskBuddy.Protocol.Tests/*`, `.github/workflows/build.yml`

**Interfaces:**
- Produces: records `PcStats(float CpuLoad, float? CpuTemp, float GpuLoad, float? GpuTemp, uint RamUsedMb, uint RamTotalMb, uint VramUsedMb, uint VramTotalMb, string GpuName)`, `MediaInfo(string Title, string Artist, string App, bool Playing, int PositionS, int DurationS, byte Volume, uint ArtId)`, `AppSlot(byte Slot, string Name, uint IconId)`, `BoardConfig(string? MoonrakerUrl, string? MoonrakerKey, BambuConfig? Bambu, byte? Brightness, ushort? IdleDimS)`, `Command(string Cmd, int? Slot, int? Value)`; `static class Codec { string Encode(object msg); IncomingMessage Decode(string json); }` (`IncomingMessage` = Hello(nonce, version, fw) | PairCode | Cmd | State | Error | Unknown); `static class Frames { byte[] Art(uint id, ReadOnlySpan<byte> rgb565); byte[] Icon(uint id, ...); byte[] OtaChunk(uint seq, ...); }`; `static class Pairing { byte[] DeriveKey(int code, string nonce); string Mac(byte[] key, string nonce); }` (same HMAC-SHA256 definitions as firmware Task 7); `static byte[] Rgb565.FromRgba(ReadOnlySpan<byte> rgba, int w, int h)` (little-endian, matches LVGL `LV_COLOR_16_SWAP 0`).

- [ ] **Step 1: Failing tests:** `Encode_Stats_OmitsNullCpuTemp`, `Decode_Cmd_AppLaunch_ReadsSlot`, `Decode_UnknownType_ReturnsUnknown`, `Pairing_KnownVector_MatchesFirmware` (same key/nonce/hex as firmware `test_pair_check_accepts_known_vector`), `Frames_Art_HeaderLayout` (kind 0x01, LE id), `Rgb565_PureRed_Is_F800`.
- [ ] **Step 2:** `dotnet test companion/tests/DeskBuddy.Protocol.Tests` → FAIL; implement; → PASS.
- [ ] **Step 3:** `build.yml`: on push/PR, `ubuntu-latest` runs Protocol+Core tests; `windows-latest` builds the whole solution; `ubuntu-latest` runs `pio test -e native` and `pio run -e cyd` for firmware.
- [ ] **Step 4:** Commit "Scaffold companion and protocol library".

### Task 2: Board connection, discovery, pairing

**Files:**
- Create: `src/DeskBuddy.Core/BoardConnection.cs`, `ITransport.cs`, `WsTransport.cs`, `SerialTransport.cs`, `Discovery.cs`
- Test: `tests/DeskBuddy.Core.Tests/BoardConnectionTests.cs`

**Interfaces:**
- Produces: `interface ITransport { Task ConnectAsync(CancellationToken); Task SendTextAsync(string); Task SendBinaryAsync(byte[]); IAsyncEnumerable<TransportMessage> ReadAsync(CancellationToken); }`; `class BoardConnection { BoardConnection(Func<ITransport> factory, Config config, TimeProvider time); event Action<ConnectionStatus> StatusChanged; event Action<Command> CommandReceived; event Action<int> PairCodeRequested; Task RunAsync(CancellationToken); Task<bool> PairAsync(int code); Task SendAsync(object message); Task SendFrameAsync(byte[] frame); }`; `enum ConnectionStatus { Searching, Connecting, NeedsPairing, Connected, Offline }`. Reconnect backoff 1, 2, 5, 10, 30 s. `Discovery.FindAsync(TimeSpan)` → host/port from `_deskbuddy._tcp`, else `config.ManualAddress`, else first CH340 COM port (VID 1A86 PID 7523) for `SerialTransport` at 921600.

- [ ] **Step 1: Failing tests (fake transport + `FakeTimeProvider`):** `Connects_Authenticates_WithStoredKey`, `UnknownBoard_RaisesNeedsPairing`, `Pair_StoresKey_ThenAuthenticates`, `TransportDrop_ReconnectsWithBackoff` (1 s then 2 s), `Unauthorized_ClearsKey_AndRequestsPairing`.
- [ ] **Step 2:** Run → FAIL; implement; → PASS.
- [ ] **Step 3:** Integration on Linux against the real board with a tiny console harness (`dotnet run --project tools/ConnTest` using Core only): pair, see `Connected`.
- [ ] **Step 4:** Commit "Add board connection and pairing".

### Task 3: PC stats source

**Files:**
- Create: `src/DeskBuddy.Core/IStatsSource.cs`, `src/DeskBuddy.Companion/Windows/LhmStatsSource.cs`, `src/DeskBuddy.Core/Engine.cs`
- Test: `tests/DeskBuddy.Core.Tests/EngineStatsTests.cs`

**Interfaces:**
- Produces: `interface IStatsSource : IDisposable { PcStats Read(); }`; `class Engine { Engine(BoardConnection, IStatsSource, IMediaSource, ILauncher, Config, TimeProvider); Task RunAsync(CancellationToken); }` — sends stats every 1 s only while `Connected`.
- `LhmStatsSource`: `Computer { IsCpuEnabled, IsGpuEnabled, IsMemoryEnabled }`; CPU load = "CPU Total", CPU temp = "Core (Tctl/Tdie)" or "CPU Package" (null if no value); GPU = first discrete GPU (NVIDIA/AMD over Intel) "GPU Core" load/temp, "GPU Memory Used/Total"; RAM from "Memory Used/Available".

- [ ] **Step 1: Failing tests:** `SendsStatsEverySecond_WhenConnected` (3 s fake time → 3 messages), `NoStats_WhenNotConnected`.
- [ ] **Step 2:** Run → FAIL; implement Engine stats loop; → PASS.
- [ ] **Step 3:** Implement `LhmStatsSource` (Windows-only, verified in Task 9 on the gaming PC).
- [ ] **Step 4:** Commit "Add PC stats source".

### Task 4: Media source and controls

**Files:**
- Create: `src/DeskBuddy.Core/IMediaSource.cs`, `src/DeskBuddy.Companion/Windows/SmtcMediaSource.cs`
- Test: `tests/DeskBuddy.Core.Tests/EngineMediaTests.cs`

**Interfaces:**
- Produces: `interface IMediaSource { event Action<MediaInfo, byte[]? artRgba96> Changed; MediaInfo Current { get; } Task PlayPauseAsync(); Task NextAsync(); Task PreviousAsync(); Task SetVolumeAsync(byte percent); }`. Engine: on `Changed` sends `media`; when art bytes change (hash), new `ArtId` + art frame; commands `media.playpause|next|prev|volume` routed to the source.
- `SmtcMediaSource`: `GlobalSystemMediaTransportControlsSessionManager`, choose session whose `SourceAppUserModelId` contains "Spotify" else `GetCurrentSession()`; thumbnail → decode → 96×96 RGBA; volume via NAudio `MMDeviceEnumerator` default render endpoint.

- [ ] **Step 1: Failing tests:** `MediaChange_SendsMedia`, `SameArt_NotResent`, `NewArt_SendsFrameWithNewId`, `NoSession_SendsNotPlayingEmpty`, `VolumeCommand_ClampedTo100`.
- [ ] **Step 2:** Run → FAIL; implement Engine media; → PASS.
- [ ] **Step 3:** Implement `SmtcMediaSource`.
- [ ] **Step 4:** Commit "Add media source and controls".

### Task 5: App launchers and icons

**Files:**
- Create: `src/DeskBuddy.Core/ILauncher.cs`, `src/DeskBuddy.Core/Config.cs`, `src/DeskBuddy.Companion/Windows/ProcessLauncher.cs`, `src/DeskBuddy.Companion/Windows/IconExtractor.cs`
- Test: `tests/DeskBuddy.Core.Tests/LauncherTests.cs`, `ConfigTests.cs`

**Interfaces:**
- Produces: `record AppEntry(string Name, string Target, string? Args)`; `class Config { List<AppEntry> Apps (max 6); string? ManualAddress; string? MoonrakerUrl; string? MoonrakerKey; string BambuRegion = "global"; byte Brightness = 80; ushort IdleDimS = 300; static Config Load(string path); void Save(string path); }`; `interface ILauncher { LaunchResult Launch(AppEntry); byte[]? IconRgba48(AppEntry); }` with `enum LaunchResult { Ok, NotFound, Failed }`. Engine on connect sends `apps` + one icon frame per slot (icon id = stable hash of target); `app.launch` with slot outside configured range → ignored.
- Default apps on first run: Spotify (`spotify:`), Steam (`steam:`), Discord (`discord:`), File Explorer (`explorer.exe`), Settings (`ms-settings:`) — editable.

- [ ] **Step 1: Failing tests:** `Launch_SlotOutOfRange_Ignored`, `Launch_NotFound_RaisesNotification`, `Config_ClampsToSixApps`, `Config_RoundTrip`, `Config_NoSecretsInJson` (Bambu token never serialised to config.json).
- [ ] **Step 2:** Run → FAIL; implement; → PASS.
- [ ] **Step 3:** Implement `ProcessLauncher` (`Process.Start` with `UseShellExecute = true`) and `IconExtractor` (`Icon.ExtractAssociatedIcon`, URI → protocol handler exe from `HKCR\<scheme>\shell\open\command`).
- [ ] **Step 4:** Commit "Add app launchers and icons".

### Task 6: Bambu sign-in and token refresh

**Files:**
- Create: `src/DeskBuddy.Core/Bambu/BambuAuth.cs`, `ITokenStore.cs`, `src/DeskBuddy.Companion/Windows/DpapiTokenStore.cs`
- Test: `tests/DeskBuddy.Core.Tests/BambuAuthTests.cs` (mocked `HttpMessageHandler`)

**Interfaces:**
- Produces: `class BambuAuth { BambuAuth(HttpClient, ITokenStore, string region); Task<LoginStep> LoginAsync(string email, string password); Task<LoginStep> SubmitCodeAsync(string email, string code); Task<IReadOnlyList<BambuDevice>> DevicesAsync(); Task<bool> RefreshIfNeededAsync(DateTimeOffset now); }`; `abstract record LoginStep` → `Done(BambuTokens)`, `NeedsEmailCode`, `NeedsTotp(string tfaKey)`, `Failed(string message)`; `record BambuTokens(string Access, string Refresh, DateTimeOffset Expires, string Uid)`; `record BambuDevice(string Serial, string Name, string Model, bool Online)`; `interface ITokenStore { BambuTokens? Load(); void Save(BambuTokens); void Clear(); }`.
- Endpoints (global `https://api.bambulab.com`, China `https://api.bambulab.cn`): `POST /v1/user-service/user/login` (`{account,password}` → `accessToken`/`refreshToken`/`expiresIn`, or `loginType: "verifyCode"` / `"tfa"`), `POST /v1/user-service/user/sendemail/code`, `POST /v1/user-service/user/login` with `{account, code}`, TOTP via `POST /api/sign-in/tfa` on the `bambulab.com` site with `tfaKey`, `GET /v1/design-user-service/my/preference` → `uid`, `GET /v1/iot-service/api/user/bind` → devices, `POST /v1/user-service/user/refreshtoken`. Mark in code comments that these are unofficial and mirror the ha-bambulab integration; verify against its current source before implementing.
- After `Done`, Engine sends `config { bambu: {token, uid, serial, region} }` to the board; refresh when < 14 days left.

- [ ] **Step 1: Failing tests:** `Login_Direct_ReturnsDone`, `Login_VerifyCode_RequestsCodeEmail`, `SubmitCode_Wrong_ReturnsFailedWithMessage`, `Login_Tfa_ReturnsNeedsTotp`, `Refresh_WhenUnder14Days`, `Refresh_Failure_ClearsTokens_AndFlagsSignIn`, `PasswordNeverPersisted` (token store receives only tokens).
- [ ] **Step 2:** Run → FAIL; implement; → PASS.
- [ ] **Step 3:** Implement `DpapiTokenStore` (`ProtectedData.Protect`, CurrentUser, file `%LOCALAPPDATA%\DeskBuddy\bambu.bin`).
- [ ] **Step 4:** Commit "Add Bambu sign-in".

### Task 7: Tray app, settings window, install

**Files:**
- Create: `src/DeskBuddy.Companion/Program.cs`, `TrayApp.cs`, `SettingsForm.cs`, `Install.cs`

**Interfaces:**
- Consumes: everything above.
- Tray: icon + tooltip with `ConnectionStatus`; menu: Open Settings, Pause Updates, Quit. Pair prompt: when `NeedsPairing`, a small dialog "Enter the 6-digit code shown on Desk Buddy". Single instance (named mutex).
- Settings (TabControl): **Board** (status, address override, Unpair, firmware version + Update Firmware), **Apps** (list of 6 with Browse…/URI, reorder), **Printers** (Moonraker URL + Test, Bambu Sign In / Sign Out with device picker; email-code and TOTP prompts), **Display** (brightness, idle dim). Saving pushes `config`.
- `Install.EnsureInstalled()`: if running outside `%LOCALAPPDATA%\DeskBuddy`, copy exe there, set Run key, relaunch from there, exit.
- Firewall: first run calls nothing elevated; mDNS failure falls back to manual address field with hint text.

- [ ] **Step 1:** Implement; build on CI Windows runner; publish artifact.
- [ ] **Step 2:** Commit "Add tray app and settings".

### Task 8: Firmware OTA push and self-update

**Files:**
- Create: `src/DeskBuddy.Core/OtaPusher.cs`, `src/DeskBuddy.Core/Updater.cs`
- Test: `tests/DeskBuddy.Core.Tests/OtaPusherTests.cs`, `UpdaterTests.cs`

**Interfaces:**
- Produces: `class OtaPusher { Task<OtaResult> PushAsync(BoardConnection, Stream firmware, IProgress<int> percent, CancellationToken); }` (`ota_begin {size, sha256}`, 4 KB chunks, waits for board `state` with new version after reboot, 90 s timeout); `enum OtaResult { Ok, Rejected, Interrupted, Timeout }`. `class Updater { Updater(HttpClient, string repo = "harisbashir/desk-buddy"); Task<ReleaseInfo?> CheckAsync(Version current); }` (GitHub `releases/latest`, assets `DeskBuddy.exe`, `firmware.bin`); self-update downloads to `DeskBuddy.new.exe`, swaps on next start.

- [ ] **Step 1: Failing tests:** `Ota_SendsBeginChunksEnd_InOrder`, `Ota_DisconnectMidway_ReturnsInterrupted`, `Ota_BoardRejects_ReturnsRejected`, `Updater_NewerTag_ReturnsRelease`, `Updater_SameTag_ReturnsNull`.
- [ ] **Step 2:** Run → FAIL; implement; → PASS.
- [ ] **Step 3:** Commit "Add OTA push and updater".

### Task 9: Release pipeline, web flasher, Windows verification

**Files:**
- Create: `.github/workflows/release.yml`, `web-flasher/index.html`, `web-flasher/manifest.json`, README install section

**Interfaces:**
- `release.yml` on tag `v*`: Windows job `dotnet publish companion/src/DeskBuddy.Companion -c Release -r win-x64 --self-contained -p:PublishSingleFile=true -p:Version=${tag}` → `DeskBuddy.exe`; Linux job `pio run -e cyd` → `firmware.bin` and merged `desk-buddy-full.bin` (`esptool.py merge_bin` bootloader 0x1000, partitions 0x8000, boot_app0 0xe000, app 0x10000); create GitHub Release with both; deploy `web-flasher/` + `desk-buddy-full.bin` to GitHub Pages (ESP Web Tools `manifest.json` → `chipFamily: "ESP32"`).
- Web flasher page: dark, one "Connect & Install" button, one-line instructions, Apple-style restraint.

- [ ] **Step 1:** Implement; tag `v0.1.0`; release appears with both assets; Pages URL flashes the board from Chrome (test from the laptop).
- [ ] **Step 2:** Windows verification with Haris on the gaming PC: download exe → SmartScreen → installs, starts with Windows; pairs over Wi-Fi; stats correct vs Task Manager (CPU/RAM/GPU), CPU temp "—" unless elevated helper used; Spotify title/art/controls/volume; each launcher opens; Bambu sign-in with email code; A1 mini card on the board shows live status; firmware update over Wi-Fi.
- [ ] **Step 3:** Fix findings; tag `v0.1.1` if needed. Commit "Add release pipeline and web flasher".

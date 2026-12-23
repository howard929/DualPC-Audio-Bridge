# DualPC Audio Bridge

[简体中文](README.md) · [**English**](README.en.md)

A lightweight, standalone Windows audio bridge for dual-PC streaming.

Mix desktop and microphone audio on the gaming PC, then route it to the HDMI playback endpoint associated with your capture card so that your streaming PC receives audio alongside video. Designed for setups that previously used OBS solely for audio monitoring and routing.

**Current version: v1.1.4 · Windows 10/11 x64 · MIT License**

## Download and get started

Visit [Releases](../../releases/latest), download the portable ZIP, extract it and launch `DualPC-Audio-Bridge.exe`.

No installer, administrator privileges, virtual audio cable or extra runtime is required. Built with native C++, Win32/GDI and WASAPI shared-mode audio. It does not capture video, encode streams or send audio over the network.

## Audio routing

```text
Gaming PC ───────────────────────── Streaming PC
Desktop audio ─┐
               ├─ DualPC Audio Bridge ─ HDMI ─ Capture card ─ Streaming app
Microphone ────┘
Headphones continue playing the gaming PC's audio
```

The application handles audio routing on the gaming PC, not video capture or streaming on the second PC.

1. Keep your existing HDMI video connection and capture card setup.
2. Keep the Windows default playback device on the gaming PC set to your actual headphones or speakers, not HDMI. Disable duplicate monitoring to the same output in other apps.
3. Launch the bridge and select your actual desktop playback endpoint or follow the system default.
4. Select your microphone recording endpoint. If an XLR microphone is present on only one input channel, choose the corresponding left-to-stereo or right-to-stereo mode.
5. Select the HDMI playback endpoint associated with your capture card as the output. It must differ from the desktop capture endpoint.
6. Start with automatic processing sample rate, a 20 ms target buffer and zero added delay. Adjust the two input gains and start audio transmission.
7. Confirm both desktop audio and microphone audio on the streaming PC, and check that the gaming PC headphones have no additional microphone monitoring.

Click outside the panel to hide it without stopping audio. Left-click or right-click the tray icon to reopen it. Exiting the application stops transmission.

## Features

- Independent desktop and microphone device selection, including following the system defaults.
- Independent 0–150% digital gain and stereo peak meters; click anywhere on a slider to jump to that value, drag to fine-tune, or double-click the percentage to enter an exact value.
- Original stereo, left-to-stereo and right-to-stereo microphone modes; configurable global mute hotkey (default Ctrl + Shift + M), affecting only the bridged microphone audio.
- Automatic matching of the output endpoint's shared-mode sample rate, or manual processing rates of 44.1 / 48 / 96 / 192 kHz.
- 10 / 20 / 40 / 80 ms target buffer options and independent desktop, microphone and total output delay compensation (0–1000 ms).
- Device reconnection, error notifications, optional startup with Windows and restoration of the last transmission state.
- Native tray panel, Simplified Chinese / English, light / dark / system themes; meter UI updates stop while the panel is hidden.
- Per-user AppData configuration that persists when the EXE is moved.

Changes to advanced audio settings require applying them and may briefly interrupt audio. Gain, mute and themes take effect immediately. Summing two hot signals may clip; reduce input gains if necessary.

## Lightweight by design

The project maintainer tested v1.1.4 on a Windows 11 gaming PC (Intel Core i9-13900K), routing audio from desktop and microphone devices to a capture card in the background:

| Metric | Observed |
| --- | --- |
| CPU usage | 0–0.1% |
| Memory usage | Approximately 4.5 MB |

These are Task Manager observations on one setup, not standardized benchmark results, and do not include other processes such as Windows audio services. Actual resource usage depends on devices, drivers, audio formats and system load.

## Build from source

1. Install [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/) with the **Desktop development with C++** workload, MSVC x64/x86 tools and a Windows 10 or 11 SDK.
2. Download and extract the repository source.
3. Run `build.bat`. On success, the executable is located at `dist/DualPC-Audio-Bridge.exe`.
4. Optionally run `test.bat` for DSP, buffer and clock-drift simulation, panel positioning and gain-input unit tests.

If a build fails, review `build/build.log`. Remove personal paths and other sensitive information before sharing logs.

## Configuration and upgrades

Settings: `%LOCALAPPDATA%\DualPC Audio Bridge\settings.ini`.

When upgrading from v1.0.0, exit the old app and back up the old EXE and `DualPC-Audio-Bridge.ini`. Place the new EXE alongside the old INI and launch it. Migration occurs only when the AppData configuration does not exist, and the old INI is not automatically deleted. After verifying the migrated settings, you may remove the old INI. Existing AppData settings take precedence.

If startup with Windows is enabled, disable it and apply the change before moving the EXE, then re-enable it at the new location. To uninstall, disable automatic startup, exit and delete the EXE. Optionally remove the AppData folder to erase personal settings.

## Troubleshooting and limitations

- **No desktop audio?** Select the Windows playback endpoint actually used by the game. The capture and output endpoints must differ.
- **Microphone only on one side?** Use the correct left-to-stereo or right-to-stereo mode.
- **Crackling or unstable audio?** Try automatic sample rate and a larger target buffer (40/80 ms). Check drivers, HDMI and capture card connections. The target buffer is not measured end-to-end latency.
- **Does a manual sample rate change Windows settings?** No. It sets the application's processing/requested stream rate; Windows may perform additional shared-mode conversion. Converting 96 kHz audio to 48 kHz is resampling, not lossy codec compression.
- Devices require usable Windows WASAPI shared-mode endpoints; direct ASIO, other exclusive-mode routes and protected audio capture are not supported.
- Device changes or audio parameter updates may rebuild streams; switching is not gapless. Not every Windows version, driver, multichannel layout, display scaling or long-running workload combination has been verified.
- The EXE is unsigned. Use trusted releases or build from source; disabling system security features is unnecessary.

Please open an [issue](../../issues) with the Windows version, device names, formats, buffer settings, error details and reproduction steps.

## Contributors

| Contributor | Role |
| --- | --- |
| **Haowei Wang ([@howard929](https://github.com/howard929))** | Project creator and maintainer; requirements, product and UI direction, real-world testing and release |
| **[ChatGPT (OpenAI)](https://chatgpt.com/)** | Primary AI coding contributor; assisted with C++ implementation, audio engine, native UI, debugging, test code and documentation |

This is a human-led, AI-assisted project. See [CONTRIBUTORS.md](CONTRIBUTORS.md). Issues and pull requests are welcome.

## License

[MIT License](LICENSE). Free to use, modify, distribute and integrate into other projects, including commercial software, provided that the copyright and license notices are retained in copies or substantial portions. Links to the original repository are appreciated.

[Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md)

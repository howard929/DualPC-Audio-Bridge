# 贡献指南 / Contributing

欢迎提交 Issue 或 Pull Request。

- 功能改进优先保证音频稳定性与低资源占用，避免引入不必要的第三方运行库。
- Bug 报告请说明 Windows 版本、设备、输入/输出格式、缓冲设置、复现步骤及错误信息；不要上传个人配置或未经处理的日志。
- 代码修改请运行 `build.bat` 和 `test.bat`，尽量提供真实设备测试结果，说明测试环境及尚未验证的场景。
- UI 修改请检查两种语言、三种主题与托盘面板交互；音频修改请检查稳定性、音量、静音和重连。
- 请不要提交本地构建输出、EXE、个人配置文件或密钥。提交的贡献遵循本仓库的 MIT 许可。

Issues and pull requests are welcome.

- Prioritize stable audio and low resource usage; avoid unnecessary dependencies.
- Include Windows version, devices, audio formats, buffer settings, reproduction steps and error details in bug reports. Do not upload personal configuration or unredacted logs.
- Run `build.bat` and `test.bat` for code changes. Include real hardware test results when possible, describing the test environment and unverified cases.
- For UI changes, verify both languages, all three themes and tray interactions. For audio changes, check stability, gain, mute and reconnection.
- Do not commit build outputs, EXEs, personal configuration files or secrets. Contributions are made under the repository's MIT license.

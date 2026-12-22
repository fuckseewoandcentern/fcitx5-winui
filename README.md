# 小狼毫 WinUI

把 [weasel-fluent](https://github.com/bpmstall/weasel-fluent) 的 Qt 界面换成 **C# + WinUI 3**，并按 [FrontierIME](https://github.com/determ1ne/FrontierIME) 的方式接入 **TSF3**：向 `ctfmon.exe` 注入 hook DLL，拦截 `InputService.dll` / `msctf.dll`。

Windows 10 21H2 上原项目 TSF3 只能注册、不能输入的原因和修复见 [docs/TSF3-Windows10-21H2.md](docs/TSF3-Windows10-21H2.md)。

## 结构

- `src/Host`：WinUI 3 候选栏、设置中心、托盘宿主。候选栏和设置页按新版中文输入法的布局排列：圆角候选条、高亮候选、翻页和展开，以及常规、快捷键、外观、词库、高级、关于。
- `src/Core`：词典 / Rime 后端、命名管道、TSF 注册、ctfmon 注入
- `native/tip`：经典 TSF TIP DLL（给需要 in-proc 对象的客户端）
- `native/tip3`：TSF3 CoreText processor + 系统 DLL hook

界面不再依赖 Qt。

## 构建

需要 Visual Studio 2022 Build Tools（MSVC + Windows SDK）和 .NET 8。

```powershell
cmake -S native -B build/native -A x64
cmake --build build/native --config Release
dotnet build src/Host/WeaselFluent.Host.csproj -c Release -p:Platform=x64
```

把 `build/native/bin` 里的 `WeaselFluent.Tip.dll`、`WeaselFluent.Tip3.dll` 复制到 Host 输出目录。

## 注册并启用 TSF3 hook

管理员终端：

```powershell
.\WeaselFluent.Host.exe --register
.\WeaselFluent.Host.exe --verify-registration
```

Windows 10 与 Windows 11 都会注册 TSF3、DualMode、LocalServer，并把输入法加入中文输入法列表。

触摸键盘会按微软拼音 TSF3 的布局表提供 12 键、单手/双手和手写，候选显示在键盘内的候选条里。

诊断 21H2 / Win11 的 TSF3 闸门：

```powershell
.\WeaselFluent.Host.exe --probe-tsf3
```

## 许可证

界面与宿主代码按 MIT 发布。Rime 引擎与词库遵循其各自许可证。

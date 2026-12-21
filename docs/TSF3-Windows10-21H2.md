# Windows 10 21H2 上 TSF3「仅注册、不能使用」的原因与修复

原项目 [FrontierIME](https://github.com/determ1ne/FrontierIME) 在 Windows 11 上通过 hook `InputService.dll` 进入 TSF3：放行第三方 `internalId`，并为该 ID 创建 CoreText processor。同一套逻辑在 Windows 10 21H2 上可以完成 TIP / LocalServer / TSF3 category 注册，但选中后无法输入。

本仓库在 Windows Server 2022（build 20348，与 Windows 10 21H2 同代输入栈）上对照了 `InputService.pdb` / `msctf.pdb` 的实际函数，结论如下。

## 注册成功不等于 TSF3 通路被打开

FrontierIME 会注册：

- `GUID_TFCAT_TIPCAP_LOCALSERVER`
- `GUID_TFCAT_TIPCAP_TSF3`
- COM `LocalServer32`

这些 API 在 Windows 10 21H2 上都会成功，所以语言列表里能看到输入法。真正决定「能不能用」的是后续 admission：

1. `msctf!Tsf3OverrideUtil::IsTsf3ProfileSupported`
2. `InputService!Tsf3OverrideUtil::IsTsf3ProfileSupported`
3. `KeyEventProcessor::DoesActiveInputProfileSupportTSF3`
4. `InputServiceFactory::CreateTsf3Processor`

## Windows 10 21H2 的硬编码闸门

对本机 `InputService.dll`（PDB `B56D355FF536E546A7C0A733BEC85476`）反汇编后：

### 1. `IsTsf3ProfileSupported` 只放行微软输入法 CLSID

`msctf.dll` RVA `0xACD08` 与 `InputService.dll` RVA `0xE03A0` 都会把 profile CLSID 和一组微软输入法 GUID 比较，例如：

- `{81d4e9c9-1d3b-41bc-9e6c-4b40bf79e35e}` 微软拼音
- `{03b5835f-f03c-411b-9ce2-aa23e1171e36}` 日文 IME
- `{6a498709-e00b-4c45-a018-8f9e4081ae40}` 等

第三方 CLSID 不在名单里，函数返回 false。TSF3 category 已经写进注册表，但系统不会把该 profile 当成可运行的 TSF3 IME。

### 2. `DoesActiveInputProfileSupportTSF3` 看 family nibble，不看第三方 ID

`InputService.dll` RVA `0x692C0`：

```text
and  internalId, 0xF0000
cmp  0xA0000 / 0xC0000 / 0xD0000
```

只有 family `0xA`、`0xC`、`0xD` 返回 true。FrontierIME 在 Windows 11 上观察到第三方 profile 的 `internalId = 0x00180804`，其 family 是 `0x80000`，在 21H2 上会被直接拒绝。

### 3. `CreateTsf3Processor` 只为微软 family 创建 processor

`InputServiceFactory::CreateTsf3Processor`（RVA `0xF6160`）按同一 family 分发：

| family | 工厂 |
| --- | --- |
| `0x30000` / `0xD0000` | `GipFactory::CreateTsf3Processor` |
| `0xA0000` / `0xC0000` | `ChsUniProcessorFactory::CreateTsf3Processor` |
| 其他 | 不创建 processor |

21H2 同时还导出静态入口 `GipFactory::CreateTsf3Processor`（RVA `0x136890`）。只 hook Windows 11 上那一个 factory 签名，会漏掉这条路径。

### 4. FrontierIME 的 hook 条件在 21H2 上对不上

原项目 hook 写成：

```cpp
if (internalId == 0x00180804 && frontierActive)
    return true; // 或创建 FrontierCoreTextProcessor
```

这依赖 Windows 11 上观察到的固定 `internalId`。Windows 10 21H2 的 admission 看的是 CLSID allowlist 和 family nibble。即使 DLL 注入成功，只要 `internalId` 不是 `0x00180804`，或者 `IsTsf3ProfileSupported` 根本没让流程走到 `DoesActive` / `CreateTsf3Processor`，hook 就不会生效。表现就是：能注册，不能输入。

另外，21H2 的 `ctfmon` 需要加载 `InputService.dll` 与 `msctf.dll`。符号解析必须使用与当前映像匹配的 PDB；把 PDB 丢在错误的 symbol cache 目录时，`SymFromName` 会失败，hook 根本装不上。

## 修复方式：继续 hook，但按 21H2 的闸门来 hook

本项目不把 Windows 10 退回到「只注册经典 TSF」。TSF3 仍然是主路径，做法与原项目相同：把轻量 DLL 注入当前会话的 `ctfmon.exe`，再 hook 系统输入 DLL。差别是 hook 点按 21H2 的真实闸门补齐，并且不再写死 `0x00180804`。

注入 `WeaselFluent.Tip3.dll` 后安装这些 hook：

1. `msctf!IsTsf3ProfileSupported`：当前 CLSID 是本输入法时返回 true
2. `InputService!IsTsf3ProfileSupported`：同上
3. `KeyEventProcessor::DoesActiveInputProfileSupportTSF3`：当前 profile 是本输入法时返回 true
4. `InputServiceFactory::CreateTsf3Processor`：当前 profile 是本输入法时创建我们的 CoreText processor
5. `GipFactory::CreateTsf3Processor`：覆盖 21H2 的静态工厂入口
6. `CThreadInputMgr::IsTsf3TIP` 的 caps overload：当前 profile 是本输入法时返回 true

身份判断读取 `KeyEventProcessor::s_activeInputProfile` 中的 LANGID、TIP CLSID 和 profile GUID，不再比较固定 `internalId`。

Windows 10 21H2 与 Windows 11 的 `s_activeInputProfile` 内存布局不同。在 Server 2022 / 21H2 上实测为 `langid @ 0x08`、`tipClsid @ 0x0C`、`profileGuid @ 0x2C`；Windows 11 上 FrontierIME 使用的布局是 `langid @ 0x10`、`tipClsid @ 0x14`、`profileGuid @ 0x34`。hook 会同时匹配这两种布局，因此同一套注册和注入可以在 Windows 10 与 Windows 11 上工作。若只按 Windows 11 偏移读取，21H2 上会把当前输入法判成“不是本输入法”，表现为能注册、能切换，但按键仍是拉丁字母。

符号通过 DbgHelp 按当前 `InputService.dll` / `msctf.dll` 解析，因此 Windows 11 与 Windows 10 21H2 走同一套注入流程。

## 触摸键盘样式和键盘内组字

触摸键盘不按语言代码选中文布局，而是用 `LayoutData.dll` 的 `GetKeyboardByTipString` 查当前 TIP 字符串。微软拼音 TSF3 的键是：

```text
0804:{5ec942f1-4fcf-4ca5-898c-f060e0065c6d}{6fd44d29-32d2-4478-8788-1551c35fa8dd}
```

它对应 `chinese-simp-mstsf3pinyin`，栈里包含：

- `Stack.Narrow.chinese-simp-12key`
- `Stack.OneTwoHanded.chinese-simp`
- `Stack.Handwriting.Chinese-simp`

第三方 TIP 不在这张表里，`GetKeyboardByTipString` 返回空，触摸键盘就只剩通用布局，候选也不会进键盘内的候选条。

本项目把 `WeaselFluent.Tip3.dll` 复制到 `C:\ProgramData\WeaselFluent` 并授予 AppContainer 读取权限，再注入 `TextInputHost.exe` 和 `TabTip.exe`。`TextInputHost` 是打包进程，不能直接加载编译输出目录里的 DLL。

注入后安装两处 hook：

- `LayoutData!GetKeyboardByTipString`：当前 TIP 是本输入法时，改用微软拼音 TSF3 的 tip 字符串查找键盘。该键盘的栈包含 12 键、单手/双手和简体中文手写。
- `tiptsf` 里应用触摸键盘布局的函数：当前活动配置是本输入法时，把布局改成 `TKBLT_OPTIMIZED` / `TKBL_OPT_SIMPLIFIED_CHINESE_PINYIN`。TSF3 激活不会把进程内 TIP 载入目标应用，所以 TabTip 原本问不到 `ITfFnGetPreferredTouchKeyboardLayout`。

组字仍走本输入法的 TSF3 CoreText processor。候选通过 `ITfCandidateListUIElementBehavior` 和 `ITfIntegratableCandidateListUIElement` 交给触摸键盘，点选后在键盘内上屏。

## 使用

以管理员身份：

```powershell
.\WeaselFluent.Host.exe --register
```

该命令会注册 TSF3 / LocalServer profile，并把 `WeaselFluent.Tip3.dll` 注入 `ctfmon.exe`。

诊断：

```powershell
.\WeaselFluent.Host.exe --probe-tsf3
```

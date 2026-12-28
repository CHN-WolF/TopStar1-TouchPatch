**中文** | [English](README_EN.md) · [使用教程](使用教程.md)

# TopStar1 触摸补丁 (`TopStar1-TouchPatch`)

![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x86-0078D6?style=flat-square)
![Language](https://img.shields.io/badge/Language-C%20Win32%20DLL-3776AB?style=flat-square)
![Input](https://img.shields.io/badge/Input-WM__POINTER%20%7C%20WM__TOUCH%20%7C%20Mouse-C96442?style=flat-square)
![MultiTouch](https://img.shields.io/badge/Multi--Touch-Up%20to%204%20Fingers-2E9B5F?style=flat-square)

面向 **《TopStar1》Windows 家用与触控屏环境** 的 `CVTouchAPI.dll` 替代动态库，专为解决以下常见痛点而设计：

- **家用触屏与鼠标无法操作**：原版游戏只识别街机 Nexio 专用触摸库，普通 Windows 触控屏进游戏后完全无响应，没有外接触控屏时也无法用鼠标正常点击与测试。
- **长按断触与误判 MISS**：Windows 默认长按/平移手势会拦截首下轻点；长按不动时鼠标光标与手指坐标错位容易把 `TouchCount` 抬成 2 导致判 `MISS`，且超过约 20ms 无回调更新会被引擎清空触点。
- **排查与回滚不便**：替换动态库后难以确认是否成功加载和上报多点坐标，自行编译部署时也容易误覆盖原始 Nexio 库。

仓库直接提供编译好的 32 位 [CVTouchAPI.dll](../CVTouchAPI.dll) 开箱替换，也可在修改源码后运行 [build.bat](../build.bat) 一键重新编译、自动备份原库并部署到上一级游戏目录。

---

## 核心功能

### Nexio API 完整兼容与 4 指多点触控
- **全符号导出兼容**：通过 `CVTouchAPI.def` 与 `CVTouchAPI.c` 完整实现游戏启动检测所需的 `CVTIsReg`、`CVTRegister`、`CVTUnRegister`、`CVTGetDeviceCount`、`CVTGetDevDetail`、`CVTStartDevice`、`CVTEnableTUIO` 及全部配套导出函数。
- **多源输入统一映射**：支持 Windows `WM_POINTER`、`WM_TOUCH` 及低级鼠标钩子/窗口左键采集（无触控屏也可纯鼠标点击拖拽），将屏幕坐标转换到游戏客户区并归一化至 `0–32767`，最高支持游戏引擎上限的 **4 根手指同时触控**。

### 音游防手势、防重影与 4ms 保活
- **屏蔽系统触控手势**：对游戏窗口子类化并调用 `RegisterPointerInputTarget`，禁用 Windows 长按右键、单指平移、轻拂与视觉反馈，确保第一下轻点即刻生效。
- **防双点误判与持续保活**：任意多点手指槽位激活时自动忽略重复鼠标点，长按期间不因单帧缺少接触标记而误清槽位，并配合 1ms 精度多媒体定时器每约 4ms 持续回调，避免触发游戏约 20ms 的超时归零。
- **运行时诊断日志**：在游戏根目录自动输出 `wintouch.log`，记录注册状态、窗口挂钩、首点坐标与多点触控计数，方便快速确认触控生效。

### 预编译开箱即用与自动备份构建
- **开箱即用预编译版**：仓库直接附带 32 位 x86 [CVTouchAPI.dll](../CVTouchAPI.dll)，无需安装编译器即可手动备份原库后直接替换使用。
- **一键编译与安全回滚**：将整个目录放入游戏根目录下（与 `Client.exe` 同级）运行 [build.bat](../build.bat)，即可重新编译、自动保留 `CVTouchAPI.nexio.dll` 原库备份（绝不覆盖已有备份）、部署到游戏根目录并清理临时文件；搭配 `TopStar1-Crack-Fix` 还可同步修复 `NexioOpen` 画面显示与首点焦点问题。

---

## 环境要求

| 项目 | 要求 | 说明 |
| :--- | :--- | :--- |
| 操作系统 | Windows 10 / 11 | 需支持 `WM_POINTER` 触控 API（32 位 x86 游戏进程） |
| 直接使用（推荐） | 无需任何开发环境 | 直接使用仓库自带的预编译 [CVTouchAPI.dll](../CVTouchAPI.dll) 替换游戏原文件即可 |
| 从源码重新编译 | Visual Studio Build Tools（x86 C 编译器） | 仅运行 [build.bat](../build.bat) 自行编译时需要（默认调用 VS 2026 Build Tools x86 环境，可按本机路径调整） |
| 配套推荐 | `TopStar1-Crack-Fix` 修补版 `Client.exe` | 可同步修复 `NexioOpen` 状态显示与窗口未聚焦时的首次点击丢弃 |

---

## 快速开始

### 方式 A：直接使用预编译版（大多数玩家推荐）

1. 先完全关闭 `Client.exe`，进入《TopStar1》游戏根目录，将原有的 `CVTouchAPI.dll` 备份重命名为 `CVTouchAPI.nexio.dll`。
2. 将本仓库根目录的 [CVTouchAPI.dll](../CVTouchAPI.dll) 复制到游戏根目录（与 `Client.exe` 同级）。
3. 启动游戏测试触摸或鼠标点击，并可查看游戏根目录生成的 `wintouch.log` 确认触控坐标上报正常。

### 方式 B：自行编译并自动部署（修改源码后使用）

1. 将整个仓库目录以单层子目录（如 `TouchPatch\`）复制到游戏根目录，与 `Client.exe`、`CVTouchAPI.dll` 放在同一层级（切勿多套一层文件夹）。
2. 关闭 `Client.exe`，在 `TouchPatch\` 中双击运行 [build.bat](../build.bat) 完成编译、自动备份 `CVTouchAPI.nexio.dll` 并覆盖上一级目录的 `CVTouchAPI.dll`。
3. 重新启动游戏即可生效。

> 详细部署位置示意图、音游触控防断触原理解析、`wintouch.log` 判读方法、与 `TopStar1-Crack-Fix` 联动说明及故障排查，请查看 **[使用教程](使用教程.md)**。

---

## 目录结构

```text
TopStar1-TouchPatch/
├── docs/
│   ├── README.md                           # 中文首页（GitHub 仓库主页自动渲染）
│   ├── README_EN.md                        # English README
│   ├── 使用教程.md                          # 详细操作手册与故障排查（中文）
│   └── USER_GUIDE.md                       # Detailed User Guide & Troubleshooting (EN)
├── .gitattributes                          # 强制保护 Windows 批处理脚本 CRLF 换行
├── CVTouchAPI.dll                          # 预编译 32 位 x86 触摸补丁动态库（可直接替换游戏原文件）
├── CVTouchAPI.c                            # 补丁完整 C 语言源码（多点触控、鼠标钩子与手势屏蔽）
├── CVTouchAPI.def                          # Nexio CVTouchAPI 导出符号定义表
└── build.bat                               # Visual Studio x86 一键编译、自动备份与部署脚本
```

---

## 命令行 / 编译用法

在 Visual Studio x86 开发者命令行或已正确放置的 `TouchPatch\` 目录中，可使用以下命令编译：

```bat
:: 推荐：自动初始化 x86 编译环境、编译 DLL、备份原库并复制到上一级游戏目录
build.bat

:: 手动在已初始化的 x86 Native Tools 命令行中单独编译 CVTouchAPI.dll
cl /nologo /LD /O2 /W3 /D_CRT_SECURE_NO_WARNINGS CVTouchAPI.c /link /DEF:CVTouchAPI.def user32.lib winmm.lib /OUT:CVTouchAPI.dll
```

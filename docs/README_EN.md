[中文](README.md) | **English** · [User Guide](USER_GUIDE.md)

# TopStar1 TouchPatch (`TopStar1-TouchPatch`)

![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x86-0078D6?style=flat-square)
![Language](https://img.shields.io/badge/Language-C%20Win32%20DLL-3776AB?style=flat-square)
![Input](https://img.shields.io/badge/Input-WM__POINTER%20%7C%20WM__TOUCH%20%7C%20Mouse-C96442?style=flat-square)
![MultiTouch](https://img.shields.io/badge/Multi--Touch-Up%20to%204%20Fingers-2E9B5F?style=flat-square)

A drop-in replacement `CVTouchAPI.dll` for **TopStar1 on Windows home PCs and touchscreens**, built to solve these common pain points:

- **Touchscreen & mouse incompatibility**: Stock TopStar1 only communicates with cabinet Nexio touch hardware, leaving standard Windows touchscreens completely unresponsive and preventing mouse-only play or testing.
- **Hold-note drops & false MISS**: Windows press-and-hold and pan gestures delay the first tap; cursor/finger coordinate drift during stationary holds bumps `TouchCount` to `2` (causing `MISS`), and ~20 ms without updates clears active touches.
- **Diagnostics & rollback friction**: After swapping the DLL it is hard to verify touch delivery, and recompiling risks overwriting the original Nexio library.

Copy the prebuilt 32-bit [CVTouchAPI.dll](../CVTouchAPI.dll) straight into your game folder for immediate use, or run [build.bat](../build.bat) after editing the C source to rebuild, back up the original DLL, and deploy automatically.

---

## Key Features

### Full Nexio API Shim & 4-Finger Multi-Touch
- **Complete Export Compatibility**: Implements `CVTIsReg`, `CVTRegister`, `CVTUnRegister`, `CVTGetDeviceCount`, `CVTGetDevDetail`, `CVTStartDevice`, `CVTEnableTUIO`, and all remaining Nexio stubs via `CVTouchAPI.def` and `CVTouchAPI.c`.
- **Multi-Source Coordinate Mapping**: Captures `WM_POINTER`, `WM_TOUCH`, and low-level mouse / window clicks (allowing mouse-only play and testing), transforms screen coordinates into game client space normalized to `0–32767`, and delivers up to the game engine's **4-finger** maximum.

### Anti-Gesture, Anti-Ghosting & 4 ms Keep-Alive
- **Windows Gesture Suppression**: Subclasses the game window, calls `RegisterPointerInputTarget`, and disables press-and-hold, single-finger pan, flicks, and tablet feedback so the first tap clicks immediately.
- **No Hold-Note MISS or Timeout**: Suppresses duplicate mouse cursor points whenever any touch slot is active, keeps held slots alive across frames without `INCONTACT`, and pumps callbacks every ~4 ms (with 1 ms `winmm` timer resolution) to stay well inside the game's ~20 ms timeout.
- **Runtime `wintouch.log` Diagnostics**: Automatically logs registration, window subclassing, first point coordinates, and multi-touch counts in the game directory to confirm delivery.

### Prebuilt Drop-In DLL & Safe Rebuild Script
- **Ready-to-Use Prebuilt Binary**: Ships a compiled 32-bit x86 [CVTouchAPI.dll](../CVTouchAPI.dll) so players can drop it into the game folder without installing Visual Studio.
- **One-Click Rebuild & Rollback**: Place the folder directly inside the game root alongside `Client.exe` and run [build.bat](../build.bat) to compile, preserve `CVTouchAPI.nexio.dll` (never overwriting an existing backup), deploy to the parent folder, and clean up build artifacts; pair with `TopStar1-Crack-Fix` for accurate `NexioOpen` HUD status and first-tap focus handling.

---

## Requirements

| Component | Requirement | Notes |
| :--- | :--- | :--- |
| OS | Windows 10 / 11 | Supports `WM_POINTER` touch API for the 32-bit (x86) game process |
| Drop-In Use (Recommended) | None | Simply copy the bundled prebuilt [CVTouchAPI.dll](../CVTouchAPI.dll) into your game directory |
| Rebuilding from Source | Visual Studio Build Tools (x86 C compiler) | Required only when running [build.bat](../build.bat) (defaults to VS 2026 Build Tools x86; path is editable) |
| Recommended Companion | Patched `Client.exe` from `TopStar1-Crack-Fix` | Adds real `NexioOpen` HUD display and fixes first-tap drop before window focus settles |

---

## Quick Start

### Option A: Use the Prebuilt DLL (Recommended for Most Players)

1. Close `Client.exe`, open your TopStar1 game root directory, and back up the original `CVTouchAPI.dll` by renaming it to `CVTouchAPI.nexio.dll`.
2. Copy [CVTouchAPI.dll](../CVTouchAPI.dll) from this repository into the game root directory (next to `Client.exe`).
3. Launch the game to test touch or mouse input, and check `wintouch.log` in the game directory to confirm points are delivered.

### Option B: Rebuild from Source & Auto-Deploy

1. Copy this folder one level directly inside your game root (for example as `TouchPatch\`), right beside `Client.exe` and `CVTouchAPI.dll` — do not nest it inside another subfolder.
2. Close `Client.exe` and run [build.bat](../build.bat) inside `TouchPatch\` to compile, back up `CVTouchAPI.nexio.dll`, and copy the built DLL to the parent game directory.
3. Restart the game to use the rebuilt DLL.

> For folder placement layout, rhythm-game touch internals, reading `wintouch.log`, pairing with `TopStar1-Crack-Fix`, and troubleshooting, see the **[User Guide](USER_GUIDE.md)**.

---

## Directory Layout

```text
TopStar1-TouchPatch/
├── docs/
│   ├── README.md                           # Chinese overview (auto-rendered on GitHub home)
│   ├── README_EN.md                        # English README
│   ├── 使用教程.md                          # Detailed User Guide & Troubleshooting (ZH)
│   └── USER_GUIDE.md                       # Detailed User Guide & Troubleshooting (EN)
├── .gitattributes                          # Preserves CRLF line endings for Windows .bat files
├── CVTouchAPI.dll                          # Prebuilt 32-bit x86 touch shim DLL (drop-in ready)
├── CVTouchAPI.c                            # Full C source code (multi-touch, mouse hook & gesture blocking)
├── CVTouchAPI.def                          # Nexio CVTouchAPI module export definition file
└── build.bat                               # Visual Studio x86 build, backup & parent-folder deploy script
```

---

## CLI & Build Usage

From a Visual Studio x86 command prompt or inside a properly placed `TouchPatch\` folder:

```bat
:: Recommended: initialize x86 Build Tools, compile DLL, back up original & deploy to parent folder
build.bat

:: Manual compilation inside an already-initialized x86 Native Tools Command Prompt
cl /nologo /LD /O2 /W3 /D_CRT_SECURE_NO_WARNINGS CVTouchAPI.c /link /DEF:CVTouchAPI.def user32.lib winmm.lib /OUT:CVTouchAPI.dll
```

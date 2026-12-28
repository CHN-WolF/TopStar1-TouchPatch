[中文](使用教程.md) | **English** · [← Back to README](README_EN.md)

# TopStar1 TouchPatch · User Guide

This guide is written for **TopStar1 touchscreen players, mouse users, and developers**, covering both drop-in installation and source builds, rhythm-game touch tuning, reading `wintouch.log`, pairing with `TopStar1-Crack-Fix`, restoring the original DLL, and troubleshooting.

---

## 1. Two Installation Methods

### 1. Drop-In Prebuilt DLL (Recommended for Most Players)
If you do not need to edit the C source, no compiler is required — use the bundled 32-bit [CVTouchAPI.dll](../CVTouchAPI.dll) directly:
1. Completely close `Client.exe`.
2. Open your TopStar1 game root directory and back up the original `CVTouchAPI.dll` by renaming it to `CVTouchAPI.nexio.dll`.
3. Copy [CVTouchAPI.dll](../CVTouchAPI.dll) from this repository into the game root directory right next to `Client.exe`.
4. Launch the game and test touch or mouse input.

### 2. Rebuilding from Source Inside the Game Folder
If you want to modify `CVTouchAPI.c` and rebuild, copy this entire folder (for example as `TouchPatch\`) into the game root directory on the **same level** as `Client.exe` and `CVTouchAPI.dll`. Keep it **one level deep** — [build.bat](../build.bat) deploys to its parent directory, so nesting it further copies the DLL to the wrong path.

Correct folder layout:

```text
<GameRoot>\
├── Client.exe
├── CVTouchAPI.dll       # Active DLL loaded by the game (updated by build.bat)
└── TouchPatch\
    ├── build.bat
    ├── CVTouchAPI.c
    ├── CVTouchAPI.def
    ├── CVTouchAPI.dll
    └── docs\
```

Close `Client.exe`, then run [build.bat](../build.bat) inside `TouchPatch\`:
- The script initializes the Visual Studio 2026 Build Tools x86 environment (`vcvarsall.bat x86`) and compiles a 32-bit `CVTouchAPI.dll`.
- Before overwriting the parent folder's `CVTouchAPI.dll`, if `CVTouchAPI.nexio.dll` does not exist yet, it copies the existing DLL there as a backup (an existing backup is never overwritten).
- After copying the new DLL, it automatically cleans up temporary `.obj`, `.lib`, and `.exp` build artifacts.

---

## 2. How It Works & Rhythm-Game Touch Fixes

### 1. Nexio Initialization & 4-Finger Engine Limit
- **How It Works**: At startup, `Client.exe` loads `CVTouchAPI.dll`, checks registration state, calls `CVTRegister` to supply its touch callback, verifies device count `> 0`, queries device details, and starts the device. Once that sequence succeeds, the game marks touch input as active.
- **Engine 4-Finger Limit**: TopStar1's internal input buffer only allocates slots for **4 simultaneous touch points**, normalizing each coordinate to `0–32767` before scaling by screen dimensions. Regardless of hardware finger count, the game engine can track at most **4 fingers**, and this shim delivers up to 4 points accordingly.

### 2. Multi-Source Input Capture (WM_POINTER, WM_TOUCH & Mouse)
Once `CVTRegister` is called, the DLL stores the game's callback and starts a background pump thread covering three Windows input paths:
- **Multi-Touch (`WM_POINTER` & `WM_TOUCH`)**: Installs a `WH_GETMESSAGE` hook on process threads, subclasses the game window, and calls `RegisterPointerInputTarget` to receive `WM_POINTERDOWN`, `WM_POINTERUPDATE`, and `WM_POINTERUP` (via `GetPointerFrameInfo`) as well as legacy `WM_TOUCH`, assigning each finger its own slot.
- **Mouse Fallback (`WH_MOUSE_LL` & Window Clicks)**: Supports touchscreens that forward the primary finger as mouse input, and allows mouse-only users to click and drag seamlessly (`TouchCount = 1` when using mouse input alone).

### 3. Disabling Gestures, Preventing Duplicate Points & 4 ms Heartbeat
- **Pain Point**: Playing TopStar1 on a Windows touchscreen commonly hits three issues — Windows press-and-hold delays or swallows the first tap, holding a note triggers false `MISS` judgments, and stationary holds drop after a brief moment.
- **Root Cause**:
  1. By default, Windows enables press-and-hold right-click gestures, single-finger panning, and flicks on desktop windows.
  2. During gameplay, single-finger tracking requires `TouchCount == 1` (counts `> 1` switch to multi-touch logic). While holding a finger still, the touchscreen's mirrored mouse cursor can drift slightly from the pointer slot; reporting both simultaneously bumps `TouchCount` to `2` and registers a `MISS`.
  3. The game's input poller resets the active touch count to `0` if no callback arrives for roughly **20 ms**, and some touch drivers omit the `INCONTACT` flag on stationary update frames.
- **How It Works & Outcome**:
  1. After subclassing the game window, the shim calls `SetGestureConfig`, sets `MicrosoftTabletPenServiceProperty`, and swallows `WM_GESTURE` to disable press-and-hold, panning, and flicks so the first tap clicks immediately.
  2. Whenever any multi-touch pointer slot is down, the mouse cursor is suppressed so it never adds a duplicate second point; active slots remain held until an explicit release or cancel event arrives.
  3. The background thread raises Windows timer resolution to 1 ms (`winmm`) and dispatches normalized `0–32767` game-client coordinates every **~4 ms** while held, preventing the game's ~20 ms timeout from ever clearing active touches.

### 4. Companion Client.exe Patches in TopStar1-Crack-Fix
Two additional improvements live inside `Client.exe` rather than `CVTouchAPI.dll` and are applied by the companion **`TopStar1-Crack-Fix`** repository (`脚本\apply_client_patches.py`):
1. **Accurate `NexioOpen` Display**: Stock `Client.exe` always rendered `NexioOpen: false`; the companion patch checks the real touch initialization flag to show `true` or `false`.
2. **First-Tap Focus Fix**: Stock `Client.exe` dropped input whenever the foreground window handle did not yet match the game's recorded handle; the companion patch ensures normal input handling runs even on the first tap.

---

## 3. Verifying with wintouch.log & Restoring the Original DLL

### 1. Checking Touch Delivery via wintouch.log
At runtime, the DLL appends diagnostic lines to `wintouch.log` in the game root directory (next to `CVTouchAPI.dll`). Healthy output includes:
- `CVTRegister ...`: Confirms the game loaded this DLL and registered its touch callback;
- `window ...` / `subclass ...`: Confirms the game window was found, subclassed, and configured to block gestures;
- `first point x=... y=... count=1`: Confirms the first normalized touch coordinate reached the game;
- `multi count=2` (or `3` / `4`): Confirms simultaneous multi-touch points were delivered.

### 2. Restoring the Original Nexio DLL
1. Completely close `Client.exe`.
2. In your game root directory, copy `CVTouchAPI.nexio.dll` over `CVTouchAPI.dll` (or delete the patched `CVTouchAPI.dll` and rename `CVTouchAPI.nexio.dll` back to `CVTouchAPI.dll`).
3. **Note**: Restoring `CVTouchAPI.dll` does not revert any patches made to `Client.exe`; to revert `Client.exe` as well, restore your original `Client.exe` backup.

---

## 4. FAQ & Troubleshooting

### 1. build.bat Fails to Copy CVTouchAPI.dll to the Parent Directory?
- **Root Cause**: `Client.exe` is still running and holding a lock on `CVTouchAPI.dll`, or `TouchPatch\` was nested inside an extra subfolder so `..` does not point to the game root.
- **Solution**: Close `Client.exe` completely (verify in Task Manager), make sure `TouchPatch\` sits directly inside the game root directory, and run [build.bat](../build.bat) again.

### 2. build.bat Reports "vcvarsall failed"?
- **Root Cause**: Visual Studio Build Tools (C++ x86 toolchain) is not installed, or it is installed at a different path than the Visual Studio 2026 Build Tools path configured in [build.bat](../build.bat).
- **Solution**: If you do not need to modify the source, just copy the prebuilt [CVTouchAPI.dll](../CVTouchAPI.dll) directly — no build tools needed. Otherwise, update the `vcvarsall.bat` path on line 3 of [build.bat](../build.bat) to match your local Visual Studio installation (keeping the `x86` argument).

### 3. Screen Taps Do Nothing or wintouch.log Is Not Created?
- **Root Cause**: If `wintouch.log` never appears, the game did not load this DLL (wrong folder, or accidentally compiled as 64-bit instead of 32-bit x86). If `wintouch.log` logs `pointer target failed` without point entries, permissions or the touchscreen driver mode may be blocking pointer delivery.
- **Solution**: Verify the 32-bit `CVTouchAPI.dll` is next to `Client.exe`, test left-clicking with a mouse first to confirm `first point` appears in `wintouch.log`, and confirm multi-touch works in Windows itself.

### 4. NexioOpen Still Displays "false" or the First Tap Is Ignored?
- **Root Cause**: Both behaviors are controlled inside `Client.exe` rather than `CVTouchAPI.dll`.
- **Solution**: Replace `Client.exe` with the patched build generated by **`TopStar1-Crack-Fix`** to fix both alongside this DLL.

### 5. Why Are Only Up to 4 Simultaneous Fingers Supported?
- **Root Cause**: TopStar1's engine allocates room for only 4 touch points inside its input object, leaving no space for a 5th finger.
- **Solution**: This is a hard limit of the game itself; the patch already delivers the full 4-finger capacity supported by the engine.

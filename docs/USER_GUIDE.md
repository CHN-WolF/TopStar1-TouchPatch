[中文](说明.md) | **English**

# TopStar1 TouchPatch User Guide

## How to Use

Copy the entire `TouchPatch` folder into the game root directory, right alongside `Client.exe` and `CVTouchAPI.dll`. Keep it at one level deep—`build.bat` copies the compiled DLL to its parent directory, so nesting it inside another subfolder will copy the DLL to the wrong place.

Correct directory layout:

```text
<GameRoot>\
  Client.exe
  CVTouchAPI.dll       (loaded by the game)
  TouchPatch\
    build.bat
    CVTouchAPI.c
    CVTouchAPI.def
    docs\
      README.md
      USER_GUIDE.md
```

Close `Client.exe` first, then run `build.bat` inside `TouchPatch`. The compiled DLL will be copied to the parent folder, overwriting the one loaded by the game. If the game is still running, the copy will fail—close it and run `build.bat` again.

## How the Game Originally Connects to Nexio

`Client.exe` loads `CVTouchAPI.dll` via `LoadLibrary` and resolves these exports:

`CVTIsReg`, `CVTRegister`, `CVTUnRegister`, `CVTGetDeviceCount`, `CVTGetDevDetail`, `CVTStartDevice`, `CVTEnableTUIO`

Initialization order: proceed if not registered yet, `CVTRegister` must succeed, device count must be `> 0`, and both device detail and start device must return `> 0`. Afterward, the byte at input-object offset `0xC` is set to `1` (this is the actual "touch opened" flag).

In the struct passed to `CVTRegister`, offset `0x10` is the callback and offset `0x1C` is the input object. The callback uses `cdecl` with 3 parameters: point array, point count, and input object. Each point is `0x14` bytes: `X` is a `WORD` at `0x0A`, and `Y` is a `WORD` at `0x0C`. The game divides both by `32767` and multiplies by its width and height to get screen coordinates.

The input object is `0x378` bytes total, allocated at `0x454B61` with vtable `0x56476C`. Raw points are written starting at offset `0x358` (8 bytes per point), fitting exactly 4 points before the end of the object. Thus the game supports at most 4 fingers; there is no room for a 5th.

The polling function is at `0x4473C0`. It reads touch points when object `+0xC` is `1`, and mouse input when `0`. If point count `> 0` and previous frame count was `0`, it registers a press. If points are not updated for ~20 ms, the count resets to `0`. `TouchCount` on screen reflects this count; gameplay requires `TouchCount == 1` for single-finger tracking and treats `> 1` as multi-touch.

## What This DLL Does

`CVTouchAPI.c` exports all functions expected by the game. Startup functions return success, while others return `0`. `CVTRegister` records the callback and input object and spawns a worker thread.

The thread performs three tasks:

1. **Low-level mouse hook (`WH_MOUSE_LL`)**: Touchscreens forward the first finger as mouse input. The hook records its screen coordinates. When only this path is active, the callback reports 1 point (`TouchCount = 1`).
2. **Per-thread `WH_GETMESSAGE` hook**: Intercepts `WM_POINTER` and calls `GetPointerFrameInfo`, assigning each finger its own slot and coordinates. After subclassing the game window, it calls `RegisterPointerInputTarget` so subsequent fingers also reach this handler, while disabling press-and-hold and single-finger pan gestures so the first tap isn't treated as a hold by Windows.
3. **~4 ms periodic callback**: Sends active pointer slots first. When any finger slot is active, the mouse cursor is not added as an extra point (during a stationary hold, cursor and pointer coordinates diverge, which would raise `TouchCount` to `2` and cause a `MISS` in gameplay). Slots remain active until release rather than being cleared on frames lacking `INCONTACT`. Screen coordinates are converted to game client coordinates and mapped to `0..32767`. Continuous ~4 ms callbacks prevent hitting the game's ~20 ms timeout.

Up to 4 points are sent. At runtime, `wintouch.log` is written in the game directory to verify touch point delivery.

## Two Patches in Client.exe

These two patches are outside this DLL and are applied to `Client.exe` alongside the serial and song-pack patches by `Crack\apply_client_patches.py`:

1. `NexioOpen` on screen originally pushed `"false"` unconditionally (`0x454E8E`). It now jumps to `0x684100`, checking byte `+0xC` of the input object at `0x5A33D8` to display `true` when `1` and `false` otherwise.
2. `0x468B16` originally used `je` to drop all key states to `5` when the foreground window didn't match the game's recorded handle. Changing it to `jmp` ensures normal key processing always runs so the first tap isn't ignored before focus settles.

## Rebuilding

Run `build.bat` inside `TouchPatch` using an x86 Visual Studio 2026 Build Tools environment. It builds `CVTouchAPI.dll` in the current folder, backs up the parent folder's existing `CVTouchAPI.dll` as `CVTouchAPI.nexio.dll` if not already present (without overwriting an existing backup), and copies the new DLL to the parent folder.

## Restoring the Original Nexio Library

Close `Client.exe`, then copy `CVTouchAPI.nexio.dll` in the parent folder over `CVTouchAPI.dll`.

The two byte patches inside `Client.exe` are not reverted by this; to restore `Client.exe` completely, use the original `Client.exe` from the `Crack` folder.

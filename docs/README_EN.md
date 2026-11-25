[中文](README.md) | **English**

# TopStar1 TouchPatch

A replacement `CVTouchAPI.dll` for `TopStar1` that maps Windows touch (`WM_POINTER`) and mouse input into the Nexio multi-touch callbacks expected by the game.

- `CVTouchAPI.dll`: Prebuilt 32-bit (x86) touch patch DLL.
- `CVTouchAPI.c` / `CVTouchAPI.def`: Source code and module definition file.
- `build.bat`: Rebuilds the DLL using Visual Studio x86 Build Tools, backs up the original DLL as `CVTouchAPI.nexio.dll`, and copies the patched DLL to the parent game directory.

See [USER_GUIDE.md](USER_GUIDE.md) for usage and technical details.

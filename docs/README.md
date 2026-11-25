**中文** | [English](README_EN.md)

# TopStar1 触摸补丁 (TouchPatch)

用于替换 `TopStar1` 原版 Nexio `CVTouchAPI.dll` 的 Windows 触摸补丁，支持将 Windows 触摸（`WM_POINTER`）与鼠标输入映射为游戏所需的多点触摸回调。

- `CVTouchAPI.dll`：编译好的触摸补丁动态库（32 位 x86）。
- `CVTouchAPI.c` / `CVTouchAPI.def`：补丁源码与导出表。
- `build.bat`：在 Visual Studio x86 环境下重新编译并自动备份原版 `CVTouchAPI.nexio.dll` 后覆盖上一级目录。

详细说明与技术细节见 [说明.md](说明.md)。

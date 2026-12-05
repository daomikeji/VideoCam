# VirtualCam

本项目是一个 DirectShow 虚拟摄像头，并通过命名共享内存从 `VideoCamServer` 接收 YUY2 帧。

## 构建

1. 在 Visual Studio 中安装“使用 C++ 的桌面开发”工作负载。
2. 确认 DirectShow BaseClasses 位于：
   `VirtualCam\baseclasses\DirectShow-BaseClasses\baseclasses`
3. 使用 `x64` 配置构建 `VirtualCam.sln`。

输出：

- `VirtualCam\x64\Debug\VirtualCam.dll`
- `VirtualCam\x64\Release\VirtualCam.dll`

随后构建 `VideoCamServer`，项目会把对应配置的 `VirtualCam.dll` 复制到服务端输出目录。

## 注册

以普通用户运行：

```bat
VirtualCam\register-virtual-cam.bat
```

脚本会在需要时请求管理员权限。注册后，摄像头名称为 `Canvas Virtual Cam`。

注销：

```bat
VirtualCam\unregister-virtual-cam.bat
```

## 数据格式

服务端通过 `PushNewFrameBGRA` 推送 1280x720 BGRA 帧。DLL 转换为 YUY2 后写入共享内存，DirectShow 源始终输出最新帧；服务端未运行时输出黑帧，避免应用认为摄像头不可用。

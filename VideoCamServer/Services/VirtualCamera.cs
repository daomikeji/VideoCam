using System;
using System.Runtime.InteropServices;
using VideoCamServer.Helper;

namespace VideoCamServer.Services
{
    public interface IVirtualCameraSink : IDisposable
    {
        int Width { get; }
        int Height { get; }
        int Fps { get; }
        bool IsAvailable { get; }
        void PushFrame(byte[] frameData);
        void Shutdown();
    }

    /// <summary>
    /// VirtualCam DirectShow filter 实现。
    /// 通过命名共享内存把 BGRA 帧交给虚拟摄像头的读取线程。
    /// </summary>
    public sealed class VirtualCamera : IVirtualCameraSink
    {
        private bool _isShutdown;
        private bool _isStarted;
        private bool _pushFailureLogged;
        private readonly object _pushLock = new object();

        public int Width { get; }
        public int Height { get; }
        public int Fps { get; }
        public bool IsAvailable => !_isShutdown && _isStarted;

        public VirtualCamera(int width, int height, int fps)
        {
            if (width <= 0) throw new ArgumentOutOfRangeException(nameof(width));
            if (height <= 0) throw new ArgumentOutOfRangeException(nameof(height));
            if (fps <= 0) throw new ArgumentOutOfRangeException(nameof(fps));

            Width = width;
            Height = height;
            Fps = fps;

            Initialize();
        }

        private void Initialize()
        {
            try
            {
                int version = VirtualCameraDllInterop.VideoCamVirtualCameraGetVersion();
                if (version > 0)
                {
                    _isStarted = true;
                    LogHelper.WriteInfoLog($"[VirtualCamera] VirtualCam.dll 已连接，协议版本={version} ({Width}x{Height} @ {Fps}fps)");
                }
                else
                {
                    LogHelper.WriteInfoLog("[VirtualCamera] 警告: VirtualCam.dll 返回无效版本");
                    _isStarted = false;
                }
            }
            catch (DllNotFoundException)
            {
                LogHelper.WriteInfoLog("[VirtualCamera] 错误: 找不到 VirtualCam.dll，请先构建并复制到服务端输出目录");
                _isStarted = false;
            }
            catch (EntryPointNotFoundException)
            {
                LogHelper.WriteInfoLog("[VirtualCamera] 错误: VirtualCam.dll 版本过旧，缺少 PushNewFrameBGRA 接口");
                _isStarted = false;
            }
            catch (Exception ex)
            {
                LogHelper.WriteInfoLog($"[VirtualCamera] 错误: 初始化失败 - {ex.Message}");
                _isStarted = false;
            }
        }

        public void PushFrame(byte[] frameData)
        {
            if (_isShutdown)
            {
                throw new ObjectDisposedException(nameof(VirtualCamera));
            }

            if (frameData == null)
            {
                throw new ArgumentNullException(nameof(frameData));
            }

            if (!_isStarted)
            {
                return;
            }

            int expectedLength = Width * Height * 4;
            if (frameData.Length < expectedLength)
            {
                return;
            }

            lock (_pushLock)
            {
                try
                {
                    GCHandle pinnedArray = GCHandle.Alloc(frameData, GCHandleType.Pinned);
                    try
                    {
                        IntPtr dataPtr = pinnedArray.AddrOfPinnedObject();
                        bool pushed = VirtualCameraDllInterop.PushNewFrameBGRA(
                            dataPtr,
                            Width,
                            Height,
                            Width * 4);
                        if (!pushed && !_pushFailureLogged)
                        {
                            _pushFailureLogged = true;
                            LogHelper.WriteInfoLog("[VirtualCamera] 推帧失败，请确认画面为 1280x720 且 VirtualCam.dll 已注册");
                        }
                    }
                    finally
                    {
                        pinnedArray.Free();
                    }
                }
                catch (Exception ex)
                {
                    LogHelper.WriteExceptionLog($"[VirtualCamera] 错误: 推送帧失败 - {ex.Message}");
                }
            }
        }

        public void Shutdown()
        {
            if (_isShutdown)
                return;

            _isShutdown = true;

            try
            {
                if (_isStarted)
                {
                    LogHelper.WriteInfoLog("[VirtualCamera] 虚拟摄像头推帧已停止");
                    _isStarted = false;
                }
            }
            catch (Exception ex)
            {
                LogHelper.WriteExceptionLog($"[VirtualCamera] 警告: 关闭虚拟摄像头时出错 - {ex.Message}");
            }
        }

        public void Dispose()
        {
            Shutdown();
        }
    }
}

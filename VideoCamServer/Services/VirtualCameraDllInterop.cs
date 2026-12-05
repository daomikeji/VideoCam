using System;
using System.Runtime.InteropServices;

namespace VideoCamServer.Services
{
    internal static class VirtualCameraDllInterop
    {
        private const string DllName = "VirtualCam.dll";

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        public static extern int VideoCamVirtualCameraGetVersion();

        [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
        [return: MarshalAs(UnmanagedType.Bool)]
        public static extern bool PushNewFrameBGRA(
            IntPtr frameData,
            int width,
            int height,
            int stride);
    }
}

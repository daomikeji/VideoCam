#include "pch.h"
#include "VirtualCamShared.h"

#include <cstring>
#include <mutex>

namespace
{
    std::mutex g_mappingMutex;
    HANDLE g_mappingHandle = nullptr;
    VideoCamVirtual::SharedMemory* g_sharedMemory = nullptr;
    LONG g_writeIndex = 0;

    std::mutex g_readerMutex;
    HANDLE g_readerMappingHandle = nullptr;
    VideoCamVirtual::SharedMemory* g_readerSharedMemory = nullptr;

    uint8_t ClampByte(int value)
    {
        if (value < 0)
        {
            return 0;
        }
        if (value > 255)
        {
            return 255;
        }
        return static_cast<uint8_t>(value);
    }

    void BgraToYuy2(
        const BYTE* source,
        int width,
        int height,
        int sourceStride,
        BYTE* destination)
    {
        for (int y = 0; y < height; ++y)
        {
            const BYTE* row = source + static_cast<size_t>(y) * sourceStride;
            BYTE* output = destination + static_cast<size_t>(y) * width * 2;

            for (int x = 0; x < width; x += 2)
            {
                const BYTE* p0 = row + static_cast<size_t>(x) * 4;
                const int nextX = x + 1 < width ? x + 1 : x;
                const BYTE* p1 = row + static_cast<size_t>(nextX) * 4;

                const int b0 = p0[0];
                const int g0 = p0[1];
                const int r0 = p0[2];
                const int b1 = p1[0];
                const int g1 = p1[1];
                const int r1 = p1[2];

                const int y0 = ((66 * r0 + 129 * g0 + 25 * b0 + 128) >> 8) + 16;
                const int y1 = ((66 * r1 + 129 * g1 + 25 * b1 + 128) >> 8) + 16;
                const int averageR = (r0 + r1) / 2;
                const int averageG = (g0 + g1) / 2;
                const int averageB = (b0 + b1) / 2;
                const int u = ((-38 * averageR - 74 * averageG + 112 * averageB + 128) >> 8) + 128;
                const int v = ((112 * averageR - 94 * averageG - 18 * averageB + 128) >> 8) + 128;

                output[0] = ClampByte(y0);
                output[1] = ClampByte(u);
                output[2] = ClampByte(y1);
                output[3] = ClampByte(v);
                output += 4;
            }
        }
    }

    void FillBlack(BYTE* destination, size_t byteCount)
    {
        if (destination == nullptr || byteCount == 0)
        {
            return;
        }

        for (size_t offset = 0; offset + 3 < byteCount; offset += 4)
        {
            destination[offset] = 16;
            destination[offset + 1] = 128;
            destination[offset + 2] = 16;
            destination[offset + 3] = 128;
        }
    }

    bool EnsureSharedMemory()
    {
        if (g_sharedMemory != nullptr)
        {
            return true;
        }

        g_mappingHandle = CreateFileMappingW(
            INVALID_HANDLE_VALUE,
            nullptr,
            PAGE_READWRITE,
            0,
            static_cast<DWORD>(sizeof(VideoCamVirtual::SharedMemory)),
            VideoCamVirtual::kSharedMemoryName);

        if (g_mappingHandle == nullptr)
        {
            return false;
        }

        g_sharedMemory = static_cast<VideoCamVirtual::SharedMemory*>(
            MapViewOfFile(
                g_mappingHandle,
                FILE_MAP_ALL_ACCESS,
                0,
                0,
                sizeof(VideoCamVirtual::SharedMemory)));

        if (g_sharedMemory == nullptr)
        {
            CloseHandle(g_mappingHandle);
            g_mappingHandle = nullptr;
            return false;
        }

        auto& header = g_sharedMemory->header;
        header.magic = VideoCamVirtual::kMagic;
        header.version = VideoCamVirtual::kVersion;
        header.width = VideoCamVirtual::kWidth;
        header.height = VideoCamVirtual::kHeight;
        header.stride = VideoCamVirtual::kWidth * VideoCamVirtual::kBytesPerPixel;
        header.dataSize = VideoCamVirtual::kFrameBytes;
        header.timestamp = 0;
        InterlockedExchange(&header.latestIndex, 0);
        InterlockedExchange(&header.frameCounter, 0);
        return true;
    }

    bool EnsureReaderMapping()
    {
        if (g_readerSharedMemory != nullptr)
        {
            return true;
        }

        g_readerMappingHandle = OpenFileMappingW(
            FILE_MAP_READ,
            FALSE,
            VideoCamVirtual::kSharedMemoryName);

        if (g_readerMappingHandle == nullptr)
        {
            return false;
        }

        g_readerSharedMemory = static_cast<VideoCamVirtual::SharedMemory*>(
            MapViewOfFile(
                g_readerMappingHandle,
                FILE_MAP_READ,
                0,
                0,
                sizeof(VideoCamVirtual::SharedMemory)));

        if (g_readerSharedMemory == nullptr)
        {
            CloseHandle(g_readerMappingHandle);
            g_readerMappingHandle = nullptr;
            return false;
        }

        return true;
    }
}

extern "C" __declspec(dllexport) int VideoCamVirtualCameraGetVersion()
{
    return static_cast<int>(VideoCamVirtual::kVersion);
}

extern "C" __declspec(dllexport) BOOL PushNewFrameBGRA(
    const BYTE* frameData,
    int width,
    int height,
    int stride)
{
    if (frameData == nullptr ||
        width != VideoCamVirtual::kWidth ||
        height != VideoCamVirtual::kHeight ||
        stride < width * 4)
    {
        return FALSE;
    }

    std::lock_guard<std::mutex> lock(g_mappingMutex);
    if (!EnsureSharedMemory())
    {
        return FALSE;
    }

    const LONG nextIndex = (g_writeIndex + 1) % VideoCamVirtual::kSlotCount;
    auto& slot = g_sharedMemory->slots[nextIndex];
    BgraToYuy2(frameData, width, height, stride, slot.data);

    slot.timestamp = static_cast<uint64_t>(GetTickCount64()) * 1000000ULL;
    slot.width = width;
    slot.height = height;
    slot.stride = width * VideoCamVirtual::kBytesPerPixel;
    slot.dataSize = VideoCamVirtual::kFrameBytes;

    auto& header = g_sharedMemory->header;
    header.timestamp = slot.timestamp;
    InterlockedExchange(&header.latestIndex, nextIndex);
    InterlockedIncrement(&header.frameCounter);
    g_writeIndex = nextIndex;
    return TRUE;
}

extern "C" __declspec(dllexport) BOOL PushNewFrame(BYTE* frameData, int width, int height)
{
    if (frameData == nullptr ||
        width != VideoCamVirtual::kWidth ||
        height != VideoCamVirtual::kHeight)
    {
        return FALSE;
    }

    std::lock_guard<std::mutex> lock(g_mappingMutex);
    if (!EnsureSharedMemory())
    {
        return FALSE;
    }

    const LONG nextIndex = (g_writeIndex + 1) % VideoCamVirtual::kSlotCount;
    auto& slot = g_sharedMemory->slots[nextIndex];
    std::memcpy(slot.data, frameData, VideoCamVirtual::kFrameBytes);

    slot.timestamp = static_cast<uint64_t>(GetTickCount64()) * 1000000ULL;
    slot.width = width;
    slot.height = height;
    slot.stride = width * VideoCamVirtual::kBytesPerPixel;
    slot.dataSize = VideoCamVirtual::kFrameBytes;

    auto& header = g_sharedMemory->header;
    header.timestamp = slot.timestamp;
    InterlockedExchange(&header.latestIndex, nextIndex);
    InterlockedIncrement(&header.frameCounter);
    g_writeIndex = nextIndex;
    return TRUE;
}

extern "C" __declspec(dllexport) size_t GetLatestFrame(BYTE* pBuffer, size_t bufferSize)
{
    if (pBuffer == nullptr || bufferSize < VideoCamVirtual::kFrameBytes)
    {
        return 0;
    }

    std::lock_guard<std::mutex> lock(g_readerMutex);
    if (!EnsureReaderMapping())
    {
        FillBlack(pBuffer, VideoCamVirtual::kFrameBytes);
        return VideoCamVirtual::kFrameBytes;
    }

    size_t copied = 0;
    auto& header = g_readerSharedMemory->header;
    const LONG latestIndex = InterlockedCompareExchange(
        &header.latestIndex,
        0,
        0);

    if (header.magic == VideoCamVirtual::kMagic &&
        header.version == VideoCamVirtual::kVersion &&
        latestIndex >= 0 &&
        latestIndex < VideoCamVirtual::kSlotCount)
    {
        const auto& slot = g_readerSharedMemory->slots[latestIndex];
        if (slot.width == VideoCamVirtual::kWidth &&
            slot.height == VideoCamVirtual::kHeight &&
            slot.dataSize == VideoCamVirtual::kFrameBytes)
        {
            std::memcpy(pBuffer, slot.data, VideoCamVirtual::kFrameBytes);
            copied = VideoCamVirtual::kFrameBytes;
        }
    }

    if (copied == 0)
    {
        FillBlack(pBuffer, VideoCamVirtual::kFrameBytes);
        copied = VideoCamVirtual::kFrameBytes;
    }

    return copied;
}

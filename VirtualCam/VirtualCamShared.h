#pragma once

#include <Windows.h>
#include <stdint.h>

namespace VideoCamVirtual
{
    constexpr wchar_t kSharedMemoryName[] = L"Local\\VideoCamServerVirtualCamera";
    constexpr uint32_t kMagic = 0x56435643; // VCVC
    constexpr uint32_t kVersion = 1;
    constexpr int kWidth = 1280;
    constexpr int kHeight = 720;
    constexpr int kBytesPerPixel = 2; // YUY2
    constexpr int kFrameBytes = kWidth * kHeight * kBytesPerPixel;
    constexpr int kSlotCount = 3;

    struct SharedHeader
    {
        uint32_t magic;
        uint32_t version;
        volatile LONG frameCounter;
        volatile LONG latestIndex;
        int width;
        int height;
        int stride;
        int dataSize;
        uint64_t timestamp;
    };

    struct ImageSlot
    {
        uint64_t timestamp;
        int width;
        int height;
        int stride;
        int dataSize;
        BYTE data[kFrameBytes];
    };

    struct SharedMemory
    {
        SharedHeader header;
        ImageSlot slots[kSlotCount];
    };
}

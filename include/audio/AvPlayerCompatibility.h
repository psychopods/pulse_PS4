#pragma once

#include <cstdint>

using PulseAvPlayerHandle = void*;
using PulseAvPlayerAllocate = void* (*)(void*, uint32_t, uint32_t);
using PulseAvPlayerDeallocate = void (*)(void*, void*);

struct PulseAvPlayerAllocator
{
    void* object;
    PulseAvPlayerAllocate allocate;
    PulseAvPlayerDeallocate deallocate;
    PulseAvPlayerAllocate allocateTexture;
    PulseAvPlayerDeallocate deallocateTexture;
};

struct PulseAvPlayerFileReplacement
{
    void* object;
    int32_t (*open)(void*, const char*);
    int32_t (*close)(void*);
    int32_t (*readOffset)(void*, uint8_t*, uint64_t, uint32_t);
    uint64_t (*size)(void*);
};

struct PulseAvPlayerEventReplacement
{
    void* object;
    void (*callback)(void*, int32_t, int32_t, void*);
};

struct PulseAvPlayerInitData
{
    PulseAvPlayerAllocator memory;
    PulseAvPlayerFileReplacement files;
    PulseAvPlayerEventReplacement events;
    int32_t debugLevel;
    uint32_t basePriority;
    int32_t numOutputVideoFrameBuffers;
    uint8_t autoStart;
    uint8_t reserved[3];
    const char* defaultLanguage;
};

struct PulseAvPlayerAudioInfo
{
    uint16_t channelCount;
    uint8_t reserved[2];
    uint32_t sampleRate;
    uint32_t size;
    uint8_t languageCode[4];
};

union PulseAvPlayerStreamDetails
{
    uint8_t reserved[16];
    PulseAvPlayerAudioInfo audio;
};

struct PulseAvPlayerStreamInfo
{
    uint32_t type;
    uint8_t reserved[4];
    PulseAvPlayerStreamDetails details;
    uint64_t duration;
    uint64_t startTime;
};

struct PulseAvPlayerFrameInfo
{
    uint8_t* data;
    uint8_t reserved[4];
    uint64_t timeStamp;
    PulseAvPlayerStreamDetails details;
};

static_assert(sizeof(PulseAvPlayerInitData) == 0x78);
static_assert(sizeof(PulseAvPlayerStreamInfo) == 0x28);
static_assert(sizeof(PulseAvPlayerFrameInfo) == 0x28);

extern "C"
{
    PulseAvPlayerHandle sceAvPlayerInit(PulseAvPlayerInitData* initData);
    int32_t sceAvPlayerAddSource(
        PulseAvPlayerHandle player,
        const char* filename
    );
    int32_t sceAvPlayerStart(PulseAvPlayerHandle player);
    int32_t sceAvPlayerPause(PulseAvPlayerHandle player);
    int32_t sceAvPlayerResume(PulseAvPlayerHandle player);
    int32_t sceAvPlayerJumpToTime(
        PulseAvPlayerHandle player,
        uint64_t milliseconds
    );
    int32_t sceAvPlayerStop(PulseAvPlayerHandle player);
    int32_t sceAvPlayerClose(PulseAvPlayerHandle player);
    int32_t sceAvPlayerStreamCount(PulseAvPlayerHandle player);
    int32_t sceAvPlayerGetStreamInfo(
        PulseAvPlayerHandle player,
        uint32_t streamId,
        PulseAvPlayerStreamInfo* info
    );
    uint8_t sceAvPlayerIsActive(PulseAvPlayerHandle player);
    uint8_t sceAvPlayerGetAudioData(
        PulseAvPlayerHandle player,
        PulseAvPlayerFrameInfo* audioInfo
    );
}

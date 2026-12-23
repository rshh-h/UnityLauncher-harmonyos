#pragma once
#include <ohaudio/native_audiorenderer.h>
#include <ohaudio/native_audiostreambuilder.h>
#include <stdint.h>

// Only the format fields used by PortMaster's PCM queue. No SDL device on OHOS.
typedef uint8_t Uint8;
typedef uint16_t SDL_AudioFormat;
typedef struct {
    int freq, channels, samples;
    SDL_AudioFormat format;
    uint8_t silence;
} SDL_AudioSpec;
enum {
    AUDIO_U8 = 8, AUDIO_S16LSB = 0x8010, AUDIO_S16MSB = 0x9010,
    AUDIO_S32LSB = 0x8020, AUDIO_S32MSB = 0x9020, AUDIO_F32LSB = 0x8120, AUDIO_F32MSB = 0x9120
};
#define SDL_AUDIO_BITSIZE(format) ((format) & 255)

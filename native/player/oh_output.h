// Included by opensles.c after player_fill. Keep the upstream queue, gain and callbacks.
#include <stdatomic.h>

static atomic_int non_silent;

int game_audio_active(void)
{
    return atomic_load_explicit(&non_silent, memory_order_relaxed);
}

static OH_AudioData_Callback_Result write_pcm(OH_AudioRenderer *renderer, void *context,
                                              void *data, int32_t size)
{
    obj *o = context;
    player_fill(o, data, size);
    if (!game_audio_active()) {
        const uint8_t *samples = data;
        for (int32_t i = 0; i < size; ++i) {
            if (samples[i] != o->p.spec.silence) {
                atomic_store_explicit(&non_silent, 1, memory_order_relaxed);
                break;
            }
        }
    }
    return AUDIO_DATA_CALLBACK_RESULT_VALID;
}

static SLresult engine_realize(obj *o)
{
    return SL_RESULT_SUCCESS;
}

static SLresult player_realize(obj *o)
{
    if (!o->p.is_bq) return SL_RESULT_CONTENT_UNSUPPORTED;
    SDL_AudioSpec *spec = &o->p.spec;
    OH_AudioStream_SampleFormat format;
    switch (spec->format) {
        case AUDIO_U8: format = AUDIOSTREAM_SAMPLE_U8; spec->silence = 128; break;
        case AUDIO_S16LSB: format = AUDIOSTREAM_SAMPLE_S16LE; break;
        case AUDIO_S32LSB: format = AUDIOSTREAM_SAMPLE_S32LE; break;
        case AUDIO_F32LSB: format = AUDIOSTREAM_SAMPLE_F32LE; break;
        default: return SL_RESULT_CONTENT_UNSUPPORTED;
    }

    OH_AudioStreamBuilder *b = NULL;
    OH_AudioStream_Result r = OH_AudioStreamBuilder_Create(&b, AUDIOSTREAM_TYPE_RENDERER);
    if (!r) r = OH_AudioStreamBuilder_SetSamplingRate(b, spec->freq);
    if (!r) r = OH_AudioStreamBuilder_SetChannelCount(b, spec->channels);
    if (!r) r = OH_AudioStreamBuilder_SetSampleFormat(b, format);
    if (!r) r = OH_AudioStreamBuilder_SetRendererInfo(b, AUDIOSTREAM_USAGE_GAME);
    // Keep the device callback aligned with the mixer. Large callbacks can
    // drain repeated buffers while Unity’s DSP clock advances only one block.
    if (!r) r = OH_AudioStreamBuilder_SetLatencyMode(b, AUDIOSTREAM_LATENCY_MODE_FAST);
    if (!r) r = OH_AudioStreamBuilder_SetFrameSizeInCallback(b, spec->samples);
    if (!r) r = OH_AudioStreamBuilder_SetRendererWriteDataCallback(b, write_pcm, o);
    if (!r) r = OH_AudioStreamBuilder_GenerateRenderer(b, &o->p.dev);
    if (b) OH_AudioStreamBuilder_Destroy(b);
    if (!r) r = OH_AudioRenderer_Start(o->p.dev);
    fprintf(stderr, "OHAudio %d Hz %d channels format %d result %d\n",
            spec->freq, spec->channels, format, r);
    if (r && o->p.dev) {
        OH_AudioRenderer_Release(o->p.dev);
        o->p.dev = NULL;
    }
    return r ? SL_RESULT_RESOURCE_ERROR : SL_RESULT_SUCCESS;
}

// A synchronous OHOS decoder behind PortMaster's per-codec worker.
// The extractor supplies Annex B parameter sets, access units and timestamps in us.
#include "um_internal.h"
#include <multimedia/player_framework/native_avcodec_videodecoder.h>
#include <multimedia/player_framework/native_avbuffer.h>
#include <multimedia/player_framework/native_avformat.h>
#include <multimedia/player_framework/native_avcapability.h>
#include <multimedia/player_framework/native_avcodec_audiocodec.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    um_dec base;
    OH_AVCodec *codec;
    const char *mime;
    int32_t w, h, stride, slice;
    uint8_t *csd;
    size_t csd_len;
    unsigned frames;
    int started, need_csd, audio, aac;
    int32_t rate, channels;
    uint8_t adts[7];
} decoder;

// Both OHOS codecs use the same synchronous queue contract.
#define MEDIA(d, op, ...) ((d)->audio ? OH_AudioCodec_##op((d)->codec, ##__VA_ARGS__) : \
                                        OH_VideoDecoder_##op((d)->codec, ##__VA_ARGS__))

static void release_codec(decoder *d)
{
    if (d->started) MEDIA(d, Stop);
    if (d->codec) MEDIA(d, Destroy);
    d->codec = NULL;
    d->started = 0;
    free(d->csd);
    d->csd = NULL;
    d->csd_len = 0;
}

static int audio_format(decoder *d, const um_format *in, um_format *out)
{
    if (!um_format_get_int32(in, UM_KEY_SAMPLE_RATE, &d->rate) ||
        !um_format_get_int32(in, UM_KEY_CHANNEL_COUNT, &d->channels) ||
        d->rate < 1 || d->channels < 1 || d->channels > 8) return UM_ERR_UNSUPPORTED;
    size_t len = 0, setup_len = 0;
    const uint8_t *config = um_format_get_buffer(in, "csd-0", &len);
    const uint8_t *setup = NULL;
    if (!d->aac) {
        // WebM and OHOS use separate Vorbis identification and setup packets.
        setup = um_format_get_buffer(in, "csd-1", &setup_len);
        if (!config || !len || !setup || !setup_len) return UM_ERR_MALFORMED;
    } else {
        // MP4 contains raw AAC access units, not the LATM stream expected in
        // non-ADTS mode. Use the track's AudioSpecificConfig for ADTS framing.
        if (!config || len < 2) return UM_ERR_UNSUPPORTED;
        unsigned type = config[0] >> 3;
        unsigned rate_index = ((config[0] & 7) << 1) | (config[1] >> 7);
        unsigned layout = (config[1] >> 3) & 15;
        if (type != 2 || rate_index > 12 || !layout || layout > 7) return UM_ERR_UNSUPPORTED;
        d->adts[0] = 0xff;
        d->adts[1] = 0xf1;
        d->adts[2] = ((type - 1) << 6) | (rate_index << 2) | (layout >> 2);
        d->adts[3] = (layout & 3) << 6;
        d->adts[6] = 0xfc;
    }
    d->codec = OH_AudioCodec_CreateByMime(d->mime, false);
    if (!d->codec) return UM_ERR_UNSUPPORTED;
    OH_AVFormat *fmt = OH_AVFormat_CreateAudioFormat(d->mime, d->rate, d->channels);
    if (!fmt) return UM_ERR_UNKNOWN;
    OH_AVFormat_SetIntValue(fmt, OH_MD_KEY_ENABLE_SYNC_MODE, 1);
    OH_AVFormat_SetIntValue(fmt, OH_MD_KEY_AUDIO_SAMPLE_FORMAT, SAMPLE_S16LE);
    if (d->aac) {
        OH_AVFormat_SetIntValue(fmt, OH_MD_KEY_AAC_IS_ADTS, 1);
    } else {
        OH_AVFormat_SetBuffer(fmt, OH_MD_KEY_IDENTIFICATION_HEADER, config, len);
        OH_AVFormat_SetBuffer(fmt, OH_MD_KEY_SETUP_HEADER, setup, setup_len);
    }
    OH_AVErrCode r = OH_AudioCodec_Configure(d->codec, fmt);
    OH_AVFormat_Destroy(fmt);
    if (!r) r = OH_AudioCodec_Prepare(d->codec);
    if (!r) r = OH_AudioCodec_Start(d->codec);
    um_log("OHAudioCodec %s rate %d channels %d start %d csd %zu/%zu",
           d->mime, d->rate, d->channels, r, len, setup_len);
    if (r) return UM_ERR_UNSUPPORTED;
    d->started = 1;
    um_format_set_int32(out, UM_KEY_SAMPLE_RATE, d->rate);
    um_format_set_int32(out, UM_KEY_CHANNEL_COUNT, d->channels);
    return UM_OK;
}

static int configure(um_dec *base, const um_format *in, um_format *out)
{
    decoder *d = (decoder *)base;
    release_codec(d);
    d->frames = 0;
    if (d->audio) return audio_format(d, in, out);
    if (!um_format_get_int32(in, UM_KEY_WIDTH, &d->w) ||
        !um_format_get_int32(in, UM_KEY_HEIGHT, &d->h) ||
        d->w <= 0 || d->h <= 0) return UM_ERR_UNSUPPORTED;
    size_t a = 0, b = 0;
    const void *p = um_format_get_buffer(in, "csd-0", &a);
    const void *q = um_format_get_buffer(in, "csd-1", &b);
    if (a > INT32_MAX || b > INT32_MAX - a) return UM_ERR_MALFORMED;
    d->csd_len = a + b;
    if (d->csd_len) {
        d->csd = malloc(d->csd_len);
        if (!d->csd) return UM_ERR_UNKNOWN;
        if (a) memcpy(d->csd, p, a);
        if (b) memcpy(d->csd + a, q, b);
    }
    d->need_csd = 1;
    d->stride = d->slice = 0;
    d->codec = OH_VideoDecoder_CreateByMime(d->mime);
    if (!d->codec) return UM_ERR_UNSUPPORTED;
    OH_AVFormat *fmt = OH_AVFormat_CreateVideoFormat(d->mime, d->w, d->h);
    if (!fmt) return UM_ERR_UNKNOWN;
    OH_AVFormat_SetIntValue(fmt, OH_MD_KEY_ENABLE_SYNC_MODE, 1);
    OH_AVFormat_SetIntValue(fmt, OH_MD_KEY_PIXEL_FORMAT, AV_PIXEL_FORMAT_NV12);
    OH_AVErrCode r = MEDIA(d, Configure, fmt);
    OH_AVFormat_Destroy(fmt);
    if (!r) r = MEDIA(d, Prepare);
    if (!r) r = MEDIA(d, Start);
    um_log("OHVideo %s %dx%d start %d csd %zu", d->mime, d->w, d->h, r, d->csd_len);
    if (r) return UM_ERR_UNSUPPORTED;
    d->started = 1;
    um_format_set_int32(out, UM_KEY_WIDTH, d->w);
    um_format_set_int32(out, UM_KEY_HEIGHT, d->h);
    return UM_OK;
}

static int layout(decoder *d)
{
    OH_AVFormat *f = MEDIA(d, GetOutputDescription);
    if (!f) return UM_ERR_UNKNOWN;
    if (d->audio) {
        int32_t format = SAMPLE_S16LE;
        OH_AVFormat_GetIntValue(f, OH_MD_KEY_AUDIO_SAMPLE_FORMAT, &format);
        OH_AVFormat_GetIntValue(f, OH_MD_KEY_AUD_SAMPLE_RATE, &d->rate);
        OH_AVFormat_GetIntValue(f, OH_MD_KEY_AUD_CHANNEL_COUNT, &d->channels);
        OH_AVFormat_Destroy(f);
        um_log("OHAudioCodec output %d Hz %d channels format %d", d->rate, d->channels, format);
        if (format != SAMPLE_S16LE || d->rate <= 0 || d->channels < 1 || d->channels > 8)
            return UM_ERR_UNSUPPORTED;
        return UM_OK;
    }
    int32_t format = AV_PIXEL_FORMAT_NV12;
    OH_AVFormat_GetIntValue(f, OH_MD_KEY_PIXEL_FORMAT, &format);
    OH_AVFormat_GetIntValue(f, OH_MD_KEY_VIDEO_PIC_WIDTH, &d->w);
    OH_AVFormat_GetIntValue(f, OH_MD_KEY_VIDEO_PIC_HEIGHT, &d->h);
    OH_AVFormat_GetIntValue(f, OH_MD_KEY_VIDEO_STRIDE, &d->stride);
    OH_AVFormat_GetIntValue(f, OH_MD_KEY_VIDEO_SLICE_HEIGHT, &d->slice);
    OH_AVFormat_Destroy(f);
    um_log("OHVideo pixels %d %dx%d stride %d slice %d", format, d->w, d->h, d->stride, d->slice);
    if (format != AV_PIXEL_FORMAT_NV12 || d->w <= 0 || d->h <= 0 ||
        d->stride < d->w || d->slice < d->h) return UM_ERR_UNSUPPORTED;
    return UM_OK;
}

// emit copies the planes into PortMaster's own buffer before the OH buffer is returned.
static int present(decoder *d, OH_AVBuffer *buf, OH_AVCodecBufferAttr attr, um_emit *em)
{
    if (!d->audio && !d->stride && layout(d)) return UM_ERR_UNSUPPORTED;
    const uint8_t *data = OH_AVBuffer_GetAddr(buf);
    int32_t cap = OH_AVBuffer_GetCapacity(buf);
    if (d->audio) {
        int bytes = d->channels * (int)sizeof(int16_t);
        if (!data || attr.offset < 0 || (attr.offset & 1) || attr.size > cap - (int64_t)attr.offset ||
            attr.size % bytes != 0) return UM_ERR_MALFORMED;
        int r = em->audio(em->codec, (const int16_t *)(data + attr.offset), attr.size / bytes,
                          d->channels, d->rate, attr.pts);
        if (!r && ++d->frames == 1) um_log("OHAudioCodec first output at %lld us", (long long)attr.pts);
        return r;
    }
    int64_t uv = (int64_t)d->stride * d->slice;
    int64_t end = uv + (int64_t)d->stride * ((d->h + 1LL) / 2);
    if (!data || attr.offset < 0 || end > (int64_t)cap - attr.offset) {
        um_log("OHVideo invalid frame size %d offset %d capacity %d", attr.size, attr.offset, cap);
        return UM_ERR_MALFORMED;
    }
    const uint8_t *y = data + attr.offset;
    int r = em->video_nv12(em->codec, y, d->stride, y + uv, d->stride, d->w, d->h, attr.pts);
    if (r == 0 && ++d->frames == 1) um_log("OHVideo first frame at %lld us", (long long)attr.pts);
    return r;
}

static int drain(decoder *d, um_emit *em, int eos)
{
    for (;;) {
        uint32_t index;
        OH_AVErrCode r = MEDIA(d, QueryOutputBuffer, &index, eos ? 500000 : d->audio ? 1000 : 0);
        if (r == AV_ERR_TRY_AGAIN_LATER) return eos ? UM_ERR_IO : UM_OK;
        if (r == AV_ERR_STREAM_CHANGED) {
            if (layout(d)) return UM_ERR_UNSUPPORTED;
            continue;
        }
        if (r) return UM_ERR_IO;
        OH_AVBuffer *buf = MEDIA(d, GetOutputBuffer, index);
        OH_AVCodecBufferAttr attr = {0};
        int status = UM_OK;
        if (!buf || OH_AVBuffer_GetBufferAttr(buf, &attr)) status = UM_ERR_IO;
        else if (attr.size > 0) status = present(d, buf, attr, em);
        MEDIA(d, FreeOutputBuffer, index);
        if (status || (attr.flags & AVCODEC_BUFFER_FLAGS_EOS)) return status;
    }
}

static int decode(um_dec *base, const uint8_t *data, size_t size, int64_t pts, uint32_t flags, um_emit *em)
{
    decoder *d = (decoder *)base;
    if (!d->started) return UM_ERR_STATE;
    if (d->audio && (flags & UM_BUFFER_FLAG_CODEC_CONFIG)) return UM_OK;
    if (d->aac && size > 8191 - sizeof d->adts) return UM_ERR_MALFORMED;
    int eos = !!(flags & UM_BUFFER_FLAG_END_OF_STREAM);
    uint32_t index;
    int64_t start = um_now_us();
    for (;;) {
        OH_AVErrCode r = MEDIA(d, QueryInputBuffer, &index, 5000);
        if (!r) break;
        if (r != AV_ERR_TRY_AGAIN_LATER || um_now_us() - start > 500000) {
            um_log("OHCodec input stalled %d", r);
            return UM_ERR_IO;
        }
        if (drain(d, em, 0)) return UM_ERR_IO;
    }
    OH_AVBuffer *buf = MEDIA(d, GetInputBuffer, index);
    uint8_t *dst = buf ? OH_AVBuffer_GetAddr(buf) : NULL;
    int32_t cap = buf ? OH_AVBuffer_GetCapacity(buf) : 0;
    size_t prefix = d->need_csd && size && !(flags & UM_BUFFER_FLAG_CODEC_CONFIG) ? d->csd_len : 0;
    if (d->aac && size) prefix = sizeof d->adts;
    if (!dst || cap <= 0 || size > (size_t)cap || prefix > (size_t)cap - size) {
        um_log("OHCodec input %zu + %zu exceeds capacity %d", prefix, size, cap);
        MEDIA(d, Stop);
        d->started = 0;
        return UM_ERR_MALFORMED;
    }
    if (prefix && d->aac) {
        size_t n = size + prefix;
        memcpy(dst, d->adts, prefix);
        dst[3] |= n >> 11;
        dst[4] = n >> 3;
        dst[5] = (n << 5) | 31;
    } else if (prefix) memcpy(dst, d->csd, prefix);
    if (size) memcpy(dst + prefix, data, size);
    OH_AVCodecBufferAttr attr = { .pts = pts, .size = (int32_t)(prefix + size) };
    if (flags & UM_BUFFER_FLAG_KEY_FRAME) attr.flags |= AVCODEC_BUFFER_FLAGS_SYNC_FRAME;
    if (flags & UM_BUFFER_FLAG_CODEC_CONFIG) attr.flags |= AVCODEC_BUFFER_FLAGS_CODEC_DATA;
    if (eos) attr.flags |= AVCODEC_BUFFER_FLAGS_EOS;
    if (OH_AVBuffer_SetBufferAttr(buf, &attr) || MEDIA(d, PushInputBuffer, index))
        return UM_ERR_IO;
    d->need_csd = 0;
    return drain(d, em, eos);
}

static void flush(um_dec *base)
{
    decoder *d = (decoder *)base;
    if (!d->started) return;
    if (MEDIA(d, Flush) || MEDIA(d, Start)) d->started = 0;
    d->need_csd = !d->audio;
}

static void destroy(um_dec *base)
{
    decoder *d = (decoder *)base;
    if (d->codec) um_log("OHCodec %s delivered %u frames", d->mime, d->frames);
    release_codec(d);
    free(d);
}

um_dec *oh_decoder_create(const char *mime)
{
    int aac = !strcmp(mime, UM_MIME_AAC);
    int vorbis = !strcmp(mime, UM_MIME_VORBIS);
    if (aac) mime = OH_AVCODEC_MIMETYPE_AUDIO_AAC;
    if (vorbis) mime = OH_AVCODEC_MIMETYPE_AUDIO_VORBIS;
    if (!strcmp(mime, UM_MIME_VP8)) mime = OH_AVCODEC_MIMETYPE_VIDEO_VP8;
    if (!OH_AVCodec_GetCapability(mime, false)) return NULL;
    decoder *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->mime = mime;
    d->audio = aac || vorbis;
    d->aac = aac;
    d->base = (um_dec){ .name = d->audio ? "OHAudioCodec" : "OHVideo", .configure = configure, .decode = decode,
                        .flush = flush, .destroy = destroy };
    return &d->base;
}

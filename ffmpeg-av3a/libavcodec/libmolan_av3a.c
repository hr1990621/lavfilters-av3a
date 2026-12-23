/*
 * AVS3-P3 (Audio Vivid / AV3A) decoder wrapper using MOLAN-AV3A
 *
 * Bridges FFmpeg's libavcodec decode API to the standalone C99 MOLAN-AV3A
 * library (include/molan_av3a.h).
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "libavutil/channel_layout.h"
#include "libavutil/mem.h"
#include "avcodec.h"
#include "codec_internal.h"
#include "decode.h"

#include "molan_av3a.h"

#define AV3A_MAX_PENDING_BYTES (MOLAN_AV3A_MAX_ES_BYTES * 8)

typedef struct MolanAv3aContext {
    molan_av3a *dec;
    int16_t     pcm_buf[MOLAN_AV3A_MAX_PCM_BYTES / 2];
    uint8_t    *pending;
    size_t      pending_size;
    size_t      pending_cap;
    int         last_sample_rate;
    int         last_channels;
} MolanAv3aContext;

static int append_pending(MolanAv3aContext *ctx, const uint8_t *data, size_t size)
{
    if (!size)
        return 0;

    if (ctx->pending_size + size > ctx->pending_cap) {
        size_t new_cap = ctx->pending_cap ? ctx->pending_cap : (MOLAN_AV3A_MAX_ES_BYTES * 2);
        uint8_t *new_buf;

        while (new_cap < ctx->pending_size + size)
            new_cap *= 2;
        if (new_cap > AV3A_MAX_PENDING_BYTES) {
            /* Drop stale bytes if stream has been out of sync for too long. */
            ctx->pending_size = 0;
            if (size > AV3A_MAX_PENDING_BYTES)
                return AVERROR_INVALIDDATA;
            new_cap = AV3A_MAX_PENDING_BYTES;
        }
        new_buf = av_realloc(ctx->pending, new_cap);
        if (!new_buf)
            return AVERROR(ENOMEM);
        ctx->pending = new_buf;
        ctx->pending_cap = new_cap;
    }

    memcpy(ctx->pending + ctx->pending_size, data, size);
    ctx->pending_size += size;
    return 0;
}

static void consume_pending(MolanAv3aContext *ctx, size_t count)
{
    if (count >= ctx->pending_size) {
        ctx->pending_size = 0;
        return;
    }
    memmove(ctx->pending, ctx->pending + count, ctx->pending_size - count);
    ctx->pending_size -= count;
}

static av_cold int molan_av3a_init(AVCodecContext *avctx)
{
    MolanAv3aContext *ctx = avctx->priv_data;

    ctx->dec = molan_av3a_new();
    if (!ctx->dec) {
        av_log(avctx, AV_LOG_ERROR, "Failed to allocate MOLAN-AV3A decoder\n");
        return AVERROR(ENOMEM);
    }

    avctx->sample_fmt = AV_SAMPLE_FMT_S16;
    if (avctx->sample_rate <= 0)
        avctx->sample_rate = 48000;
    if (avctx->ch_layout.nb_channels <= 0)
        av_channel_layout_default(&avctx->ch_layout, 2);

    ctx->last_sample_rate = avctx->sample_rate;
    ctx->last_channels    = avctx->ch_layout.nb_channels;
    return 0;
}

static av_cold int molan_av3a_close(AVCodecContext *avctx)
{
    MolanAv3aContext *ctx = avctx->priv_data;

    if (ctx->dec) {
        molan_av3a_free(ctx->dec);
        ctx->dec = NULL;
    }
    av_freep(&ctx->pending);
    ctx->pending_size = 0;
    ctx->pending_cap  = 0;
    return 0;
}

static void molan_av3a_ff_flush(AVCodecContext *avctx)
{
    MolanAv3aContext *ctx = avctx->priv_data;

    if (ctx->dec)
        molan_av3a_flush(ctx->dec);
    ctx->pending_size = 0;
}

static inline int16_t clamp_s16(int32_t v)
{
    if (v > 32767)
        return 32767;
    if (v < -32768)
        return -32768;
    return (int16_t)v;
}

/*
 * DirectShow / Windows WAVEFORMATEXTENSIBLE audio renderers commonly reject
 * >8-channel PCM with unspecified masks. Fold 5.1.4 (10ch) -> 5.1 (6ch),
 * 7.1.4 (12ch) -> 7.1 (8ch), and other >8ch layouts -> 7.1 (8ch).
 */
static int fold_high_channels_s16(const int16_t *src, int in_ch,
                                  int16_t *dst, int nb_samples)
{
    int i;
    if (in_ch == 10) {
        /* 5.1.4: L,R,C,LFE,BL,BR,TFL,TFR,TBL,TBR -> 5.1 (6ch) */
        for (i = 0; i < nb_samples; i++) {
            const int16_t *s = src + (size_t)i * 10;
            int16_t *d = dst + (size_t)i * 6;
            d[0] = clamp_s16((int32_t)s[0] + ((int32_t)s[6] * 181 >> 8));
            d[1] = clamp_s16((int32_t)s[1] + ((int32_t)s[7] * 181 >> 8));
            d[2] = s[2];
            d[3] = s[3];
            d[4] = clamp_s16((int32_t)s[4] + ((int32_t)s[8] * 181 >> 8));
            d[5] = clamp_s16((int32_t)s[5] + ((int32_t)s[9] * 181 >> 8));
        }
        return 6;
    }
    if (in_ch == 12) {
        /* 7.1.4: L,R,C,LFE,BL,BR,SL,SR,TFL,TFR,TBL,TBR -> 7.1 (8ch) */
        for (i = 0; i < nb_samples; i++) {
            const int16_t *s = src + (size_t)i * 12;
            int16_t *d = dst + (size_t)i * 8;
            d[0] = clamp_s16((int32_t)s[0] + ((int32_t)s[8] * 181 >> 8));
            d[1] = clamp_s16((int32_t)s[1] + ((int32_t)s[9] * 181 >> 8));
            d[2] = s[2];
            d[3] = s[3];
            d[4] = clamp_s16((int32_t)s[4] + ((int32_t)s[10] * 181 >> 8));
            d[5] = clamp_s16((int32_t)s[5] + ((int32_t)s[11] * 181 >> 8));
            d[6] = s[6];
            d[7] = s[7];
        }
        return 8;
    }
    /* Generic >8ch fallback: fold extra channels into L/R at -6dB, output 7.1 (8ch) */
    for (i = 0; i < nb_samples; i++) {
        const int16_t *s = src + (size_t)i * (size_t)in_ch;
        int16_t *d = dst + (size_t)i * 8;
        int32_t l = s[0], r = s[1];
        int c;
        for (c = 8; c < in_ch; c++) {
            if ((c & 1) == 0)
                l += ((int32_t)s[c] >> 1);
            else
                r += ((int32_t)s[c] >> 1);
        }
        d[0] = clamp_s16(l);
        d[1] = clamp_s16(r);
        d[2] = s[2];
        d[3] = s[3];
        d[4] = s[4];
        d[5] = s[5];
        d[6] = s[6];
        d[7] = s[7];
    }
    return 8;
}

static int molan_av3a_decode_frame(AVCodecContext *avctx, AVFrame *frame,
                                   int *got_frame_ptr, AVPacket *avpkt)
{
    MolanAv3aContext *ctx = avctx->priv_data;
    size_t consumed = 0;
    size_t pcm_bytes = 0;
    int rc;

    *got_frame_ptr = 0;

    if (avpkt && avpkt->size > 0) {
        rc = append_pending(ctx, avpkt->data, (size_t)avpkt->size);
        if (rc < 0)
            return rc;
    }

    if (ctx->pending_size == 0)
        return avpkt ? avpkt->size : 0;

    rc = molan_av3a_decode(ctx->dec,
                           ctx->pending, ctx->pending_size,
                           ctx->pcm_buf, sizeof(ctx->pcm_buf),
                           &consumed, &pcm_bytes);

    if (rc == MOLAN_AV3A_ERR_SYNC) {
        av_log(avctx, AV_LOG_DEBUG, "AV3A sync lost, dropping %zu bytes\n", ctx->pending_size);
        ctx->pending_size = 0;
        return avpkt ? avpkt->size : 0;
    }

    if (rc != MOLAN_AV3A_OK) {
        av_log(avctx, AV_LOG_WARNING, "MOLAN-AV3A decode error %d, resetting decoder\n", rc);
        molan_av3a_flush(ctx->dec);
        if (consumed > 0)
            consume_pending(ctx, consumed);
        else
            consume_pending(ctx, ctx->pending_size);
        return avpkt ? avpkt->size : 0;
    }

    if (pcm_bytes == 0) {
        /* More input needed (or padding skipped). */
        if (consumed > 0)
            consume_pending(ctx, consumed);
        return avpkt ? avpkt->size : 0;
    }

    {
        molan_av3a_frame_info info;
        size_t expected_bytes;
        int out_channels;
        int ret;

        if (molan_av3a_get_frame_info(ctx->dec, &info) != MOLAN_AV3A_OK ||
            info.channels <= 0 || info.channels > 16 ||
            info.sample_rate <= 0 || info.frame_samples <= 0) {
            consume_pending(ctx, consumed ? consumed : ctx->pending_size);
            return AVERROR_INVALIDDATA;
        }

        expected_bytes = (size_t)info.channels * (size_t)info.frame_samples * sizeof(int16_t);
        if (pcm_bytes < expected_bytes) {
            consume_pending(ctx, consumed ? consumed : ctx->pending_size);
            return AVERROR_INVALIDDATA;
        }

        if (info.channels == 10)
            out_channels = 6;
        else if (info.channels > 8)
            out_channels = 8;
        else
            out_channels = info.channels;

        if (avctx->sample_rate != info.sample_rate)
            avctx->sample_rate = info.sample_rate;
        if (avctx->ch_layout.nb_channels != out_channels) {
            av_channel_layout_uninit(&avctx->ch_layout);
            av_channel_layout_default(&avctx->ch_layout, out_channels);
        }
        avctx->sample_fmt = AV_SAMPLE_FMT_S16;

        frame->nb_samples  = info.frame_samples;
        frame->sample_rate = info.sample_rate;
        frame->format      = AV_SAMPLE_FMT_S16;
        ret = av_channel_layout_copy(&frame->ch_layout, &avctx->ch_layout);
        if (ret < 0)
            return ret;

        ret = ff_get_buffer(avctx, frame, 0);
        if (ret < 0)
            return ret;

        if (info.channels > 8) {
            fold_high_channels_s16(ctx->pcm_buf, info.channels,
                                   (int16_t *)frame->data[0], info.frame_samples);
        } else {
            memcpy(frame->data[0], ctx->pcm_buf, expected_bytes);
        }
        *got_frame_ptr = 1;

        ctx->last_sample_rate = info.sample_rate;
        ctx->last_channels    = out_channels;
    }

    if (consumed > 0)
        consume_pending(ctx, consumed);

    return avpkt ? avpkt->size : 0;
}

const FFCodec ff_av3a_decoder = {
    .p.name         = "av3a",
    CODEC_LONG_NAME("AVS3-P3 Audio Vivid (MOLAN-AV3A)"),
    .p.type         = AVMEDIA_TYPE_AUDIO,
    .p.id           = AV_CODEC_ID_AV3A,
    .priv_data_size = sizeof(MolanAv3aContext),
    .init           = molan_av3a_init,
    .close          = molan_av3a_close,
    FF_CODEC_DECODE_CB(molan_av3a_decode_frame),
    .flush          = molan_av3a_ff_flush,
    .p.capabilities = AV_CODEC_CAP_DR1 | AV_CODEC_CAP_CHANNEL_CONF,
    .caps_internal  = FF_CODEC_CAP_NOT_INIT_THREADSAFE |
                      FF_CODEC_CAP_INIT_CLEANUP,
};

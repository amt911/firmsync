#include "sound.h"

#include <3ds.h>
#include <string.h>

#include "cue_accept_pcm.h" /* build/: data/cue_*.pcm, made by tools/gen-sounds.py */
#include "cue_back_pcm.h"
#include "cue_error_pcm.h"
#include "cue_move_pcm.h"
#include "log.h"

#define RATE 22050.0f
#define CHANNELS 2 /* used in turn, so a sound does not cut the one before it */

static struct {
    bool on, ready;
    s16 *pcm;                   /* every cue, one after the other, in linear memory (the DSP reads it there) */
    size_t at[FS_CUE_COUNT];    /* first sample of each */
    size_t count[FS_CUE_COUNT]; /* and how many */
    ndspWaveBuf buf[CHANNELS];
    int next;
    fs_cue_gate gate;
} snd;

static bool load_samples(void)
{
    const struct {
        const u8 *data;
        size_t size;
    } src[FS_CUE_COUNT] = {
        [FS_CUE_MOVE] = {cue_move_pcm, cue_move_pcm_size},
        [FS_CUE_ACCEPT] = {cue_accept_pcm, cue_accept_pcm_size},
        [FS_CUE_BACK] = {cue_back_pcm, cue_back_pcm_size},
        [FS_CUE_ERROR] = {cue_error_pcm, cue_error_pcm_size},
    };
    size_t total = 0;
    for (int i = 0; i < FS_CUE_COUNT; i++) {
        snd.at[i] = total / sizeof(s16);
        snd.count[i] = src[i].size / sizeof(s16);
        total += src[i].size;
    }
    snd.pcm = linearAlloc(total);
    if (snd.pcm == NULL) {
        return false;
    }
    for (int i = 0; i < FS_CUE_COUNT; i++) {
        if (src[i].size > 0) {
            memcpy(snd.pcm + snd.at[i], src[i].data, src[i].size);
        }
    }
    DSP_FlushDataCache(snd.pcm, total);
    return true;
}

static bool start(fs_lang lang)
{
    Result rc = ndspInit();
    if (R_FAILED(rc)) {
        fs_log(FS_TR(lang, "WARNING no menu sounds: ndspInit 0x%08lX (they need sdmc:/3ds/dspfirm.cdc, see the README)",
                     "AVISO sin sonidos del menú: ndspInit 0x%08lX (necesitan sdmc:/3ds/dspfirm.cdc, ver el README)"),
               (unsigned long)rc);
        return false;
    }
    if (!load_samples()) {
        fs_log("%s", FS_TR(lang, "WARNING no menu sounds: out of linear memory", "AVISO sin sonidos del menú: sin memoria lineal"));
        ndspExit();
        return false;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    float mix[12] = {1.0f, 1.0f}; /* front left and right */
    for (int c = 0; c < CHANNELS; c++) {
        ndspChnReset(c);
        ndspChnSetInterp(c, NDSP_INTERP_LINEAR);
        ndspChnSetRate(c, RATE);
        ndspChnSetFormat(c, NDSP_FORMAT_MONO_PCM16);
        ndspChnSetMix(c, mix);
    }
    return true;
}

void fs_sound_set(bool on, fs_lang lang)
{
    if (on && !snd.ready) {
        snd.ready = start(lang);
    }
    snd.on = on;
}

void fs_sound_play(fs_cue c)
{
    if (!snd.on || !snd.ready) {
        return;
    }
    c = fs_cue_pass(&snd.gate, c, osGetTime());
    if (c == FS_CUE_NONE) {
        return;
    }
    int ch = snd.next;
    snd.next = (snd.next + 1) % CHANNELS;
    ndspChnWaveBufClear(ch); /* its buffer may still be queued */
    ndspWaveBuf *b = &snd.buf[ch];
    memset(b, 0, sizeof(*b));
    b->data_pcm16 = snd.pcm + snd.at[c];
    b->nsamples = snd.count[c];
    ndspChnWaveBufAdd(ch, b);
}

void fs_sound_exit(void)
{
    if (snd.ready) {
        ndspExit(); /* the DSP stops reading the samples before they go */
        linearFree(snd.pcm);
        snd.pcm = NULL;
        snd.ready = false;
    }
    snd.on = false;
}

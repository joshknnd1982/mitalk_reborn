/* SPDX-License-Identifier: MIT
 * adapter.c: MITalk for the shared Speech Dispatcher module (sd_engine.c).
 * This licence covers the files in linux/ only, not the engine. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mitalk.h"
#include "sd_engine.h"

const char *const sdm_name = "mitalk";
const int sdm_charset = SDM_UTF8;
const int sdm_max_chunk = 400;
const int sdm_gap_ms = 0;

const SdmVoice *sdm_voices(int *n)
{
    static const SdmVoice v[] = { { "MITalk", "en-US", "none", 'm' } };
    *n = 1;
    return v;
}
int sdm_rate(void) { return SR; }
int sdm_open(const char *dir, char *err, int size)
{
    char path[1200];
    snprintf(path, sizeof path, "%s/lexicon.tsv", dir);
    if (lexicon_load(path) == 0) return 0;
    snprintf(err, (size_t)size, "MITalk can't read its lexicon, %s", path);
    return -1;
}

/* One sentence in the book's notation, as main.c speaks it. The book has one
 * speed and one voice: other rates scale the durations PROSOD gives, other
 * pitches the contour. At 50 and 50 the sound is exactly the program's. */
static void sentence(const char *notation, const SdmParams *p, double **audio, size_t *n)
{
    Utterance u;
    Tracks tr;
    double *f0, (*frames)[NKPAR];
    double k = pow(2, (50 - p->rate) / 50.0), f = pow(2, (p->pitch - 50) / 50.0);
    int total, nframes, i, at = 0;
    utt_init(&u);
    if (prosod_parse(notation, &u) != 0) { utt_free(&u); return; }
    prosod_durations(&u);
    if (p->rate != 50)
        for (i = 0; i < u.nflat; i++) {
            u.flat[i].dur = (int)(u.flat[i].dur * k + 0.5);
            if (u.flat[i].dur < 5) u.flat[i].dur = 5;
            u.flat[i].start = at;
            at += u.flat[i].dur;
        }
    total = phonet_run(&u, &tr);
    f0 = f0_contour(&u, total);
    if (p->pitch != 50) for (i = 0; i <= total; i++) f0[i] *= f;
    frames = phonet_frames(&tr, total, f0, &nframes);
    *audio = xrealloc(*audio, (*n + (size_t)nframes * NWS + 1) * sizeof **audio);
    klatt_synthesize((const double (*)[NKPAR])frames, nframes, *audio + *n);
    *n += (size_t)nframes * NWS;
    free(frames);
    free(f0);
    tracks_free(&tr);
    utt_free(&u);
}
int sdm_speak(const char *text, const SdmParams *p, const int *offs, const int *ids, int n)
{
    int ns, i;
    size_t count = 0, j;
    double *audio = NULL;
    Sentence *s = text_normalize(text, &ns);
    short *pcm;
    for (i = 0; i < ns && !sdm_out(NULL, NULL, 0, -1); i++) {
        PWord *w;
        int nw = parser_parse(&s[i], &w);
        char *notation = phono_phono2(w, nw);
        free(w);
        sentence(notation, p, &audio, &count);
        free(notation);
    }
    sentences_free(s, ns);
    if (count) {
        pcm = pcm16(audio, count);
        if (p->volume < 100) for (j = 0; j < count; j++) pcm[j] = (short)(pcm[j] * p->volume / 100);
        sdm_out_spread(pcm, (long)count, (int)strlen(text), offs, ids, n);
        free(pcm);
    }
    free(audio);
    return count ? 0 : -1;
}
void sdm_abort(void) { }                 /* a sentence takes a few milliseconds */

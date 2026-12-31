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
const int sdm_max_chunk = 250;           /* a piece is made before any of it is heard */
const int sdm_gap_ms = 0;
const int sdm_cut_at_marks = 1;
const char *const sdm_names = "";
const int sdm_has_pitch = 1;
const int sdm_has_range = 1;

const SdmVoice *sdm_voices(int *n)
{
    static const SdmVoice v[] = { { "MITalk", "en-US", "none", 'm' } };
    *n = 1;
    return v;
}
enum { O_PHONEMES };
SdmOption sdm_options[] = {
    SDM_YES_NO("Phonemes", "whether text is read as the phonemes of the MITalk book, and not as English", 0),
    SDM_END };
#define OPT(o) (sdm_options[o].value)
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
    if (p->range != 50) {                /* the contour, flatter or livelier around its middle */
        double sum = 0, mid;
        int heard = 0;
        for (i = 0; i <= total; i++) if (f0[i] > 0) { sum += log(f0[i]); heard++; }
        mid = heard ? sum / heard : 0;
        for (i = 0; i <= total; i++) if (f0[i] > 0) f0[i] = exp(mid + (log(f0[i]) - mid) * p->range / 50);
    }
    frames = phonet_frames(&tr, total, f0, &nframes);
    *audio = xrealloc(*audio, (*n + (size_t)nframes * NWS + 1) * sizeof **audio);
    klatt_synthesize((const double (*)[NKPAR])frames, nframes, *audio + *n);
    *n += (size_t)nframes * NWS;
    free(frames);
    free(f0);
    tracks_free(&tr);
    utt_free(&u);
}
void sdm_configure(void) { }
/* Each sentence is passed on as soon as it is made. */
int sdm_speak(const char *text, const SdmParams *p, const int *offs, const int *ids, int n)
{
    int ns = 0, i, m = 0;
    size_t len = strlen(text), done = 0, all = 0;
    Sentence *s = OPT(O_PHONEMES) ? NULL : text_normalize(text, &ns);
    if (OPT(O_PHONEMES)) ns = 1;
    for (i = 0; i < ns; i++) all += s ? (size_t)s[i].n : 1;
    for (i = 0; i < ns && !sdm_out(NULL, NULL, 0, -1); i++) {
        double *audio = NULL;
        size_t count = 0, j;
        int first = m, a = all ? (int)(len * done / all) : 0, b;
        if (s) {
            PWord *w;
            int nw = parser_parse(&s[i], &w);
            char *notation = phono_phono2(w, nw);
            free(w);
            sentence(notation, p, &audio, &count);
            free(notation);
            done += (size_t)s[i].n;
        } else { sentence(text, p, &audio, &count); done = 1; }
        /* the text this sentence came from, by its share of the words */
        b = i + 1 == ns || !all ? (int)len : (int)(len * done / all);
        while (m < n && (offs[m] < b || i + 1 == ns)) m++;
        if (count) {
            short *pcm = pcm16(audio, count);
            int *o = m > first ? (int *)xmalloc((size_t)(m - first) * sizeof *o) : NULL, k;
            for (k = first; k < m; k++) o[k - first] = offs[k] - a < 0 ? 0 : offs[k] - a;
            if (p->volume < 100) for (j = 0; j < count; j++) pcm[j] = (short)(pcm[j] * p->volume / 100);
            sdm_out_spread(pcm, (long)count, b - a, o, ids + first, m - first);
            free(o);
            free(pcm);
        }
        free(audio);
    }
    if (s) sentences_free(s, ns);
    return ns ? 0 : -1;
}
void sdm_abort(void) { }                 /* a sentence takes a few milliseconds */

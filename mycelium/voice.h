/* Included after the Neo Leo types. All views are borrowed for this
 * choice only. Nothing here is serialized or advances Leo's RNG. */
#ifndef LEO_ISLAND_VOICE_H
#define LEO_ISLAND_VOICE_H
#include "island.h"
#include "sleep.h"

typedef struct {
    SleepVoice sleep;
    int disabled;
    uint64_t muted;
    IslandSupport seat[NEO_SEATS];
    unsigned supported;
} IslandVoice;

static void island_prepare(IslandVoice *voice, const NeoParliament *p,
                           const Leo *leo, const uint16_t *history, int n) {
    for (int e = NEO_READERS; e < NEO_SEATS; ++e)
        voice->seat[e] = (IslandSupport){.veto=UINT16_MAX};
    voice->supported = 0;
    voice->sleep.candidates = 0;
    voice->sleep.support = (IslandSupport){.veto=UINT16_MAX};
    if (voice->disabled || !p->field_opening || p->opening || !p->gain ||
        p->no_episodes || p->legacy || n <= 0) return;
    if (voice->sleep.id && voice->sleep.id != voice->muted)
        sleep_prepare(&voice->sleep, leo, history, n);
    const NeoMemory *m = &p->memory;
    for (int e = NEO_READERS; e < NEO_SEATS; ++e) {
        uint64_t id = p->source[e];
        if (!id || id >= m->human_turns || id == voice->muted || p->gate[e] <= 0) continue;
        for (unsigned i = 0; i < m->episode_count; ++i) {
            const NeoEpisode *ep = &m->episode[i];
            if (ep->id != id) continue;
            voice->seat[e] = island_support(ep->token, ep->count, history, (unsigned)n);
            break;
        }
    }
}

/* One continuous vote, scoped to candidates that passed Leo's word law.
 * The gates already sum to one across the whole assembly. */
static float island_delta(const IslandVoice *voice, const NeoParliament *p, uint16_t id) {
    float vote = 0;
    for (int e = NEO_READERS; e < NEO_SEATS; ++e) {
        const IslandSupport *s = &voice->seat[e];
        if (s->total) vote += p->gate[e] * (float)island_count(s, id) / (float)s->total;
    }
    return 2.0f * vote;
}

static void island_trace(const IslandVoice *voice, const NeoParliament *p, uint16_t id, float old) {
    if (voice->disabled) return;
    fprintf(p->trace, ",\"supported_candidates\":%u,\"island_delta\":%.9g,\"islands\":[",
            voice->supported, island_delta(voice, p, id));
    int written = 0;
    for (int e = NEO_READERS; e < NEO_SEATS; ++e) {
        const IslandSupport *s = &voice->seat[e];
        if (!s->total && s->veto == UINT16_MAX) continue;
        fprintf(p->trace, "%s{\"episode\":%llu,\"depth\":%u,\"total\":%u,"
                "\"selected_count\":%u,\"veto\":%d}", written++ ? "," : "",
                (unsigned long long)p->source[e], s->depth, s->total, island_count(s, id),
                s->veto == UINT16_MAX ? -1 : (int)s->veto);
    }
    fputc(']', p->trace);
    const SleepVoice *v = &voice->sleep;
    if (v->id && v->id != voice->muted && !p->opening) {
        const IslandSupport *s = &v->support;
        fprintf(p->trace, ",\"returning\":{\"episode\":%llu,\"tick\":%llu,\"cue\":\"%s\","
                "\"depth\":%u,\"total\":%u,\"veto\":\"%s\",\"candidates\":%u,\"delta\":%.9g}",
                (unsigned long long)v->id, (unsigned long long)v->tick, v->cue,
                s->depth, s->total, s->veto == UINT16_MAX ? "" : v->words.bytes + s->veto,
                v->candidates, old);
    }
}
#endif

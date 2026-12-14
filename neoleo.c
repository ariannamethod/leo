/* Neo Leo: four causal co-occurrence readers in Leo's own meaning field.
 * The ordinary leo target compiles without these three optional hooks.
 * No pretrained body, gradient tape or external runtime is needed. */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stddef.h>
static void neo_prepare(void *, const float *, const uint16_t *, int);
static float neo_score(void *, uint16_t, const float *, float);
static void neo_choice(void *, uint16_t);
#define LEO_EXPERT_PREPARE neo_prepare
#define LEO_EXPERT_SCORE neo_score
#define LEO_EXPERT_CHOICE neo_choice
#define main leo_service_main
#include "leo.c"
#undef main

#define NEO_READERS 4
#define NEO_SEATS 8
#define NEO_EPISODES 32
#define NEO_EPISODE_TOKENS 256
#define NEO_REPLAY_INTERVAL 32u
#define NEO_GAIN 0.75f

/* Each reader accumulates directional co-occurrences at one time scale.
 * These are online statistics, with no optimizer or pretrained tensors.
 * A target is observed AFTER its prediction has been scored. */
static const float neo_decay[NEO_READERS] = {0.0f, 0.5f, 0.85f, 0.97f};
typedef struct {
    float association[LEO_DIM][LEO_DIM];
    float heard[LEO_DIM];
    float quality;
    uint64_t observations;
} NeoExpert;

typedef struct {
    NeoExpert expert[NEO_READERS];
    uint64_t human_turns;
} NeoMemoryV1;

typedef struct {
    uint64_t id;
    uint16_t count, truncated;
    uint16_t token[NEO_EPISODE_TOKENS];
    float key[LEO_DIM];
} NeoEpisode;

#ifdef LEO_MYCELIUM
#include "mycelium/bank.h"
#endif

typedef struct {
    NeoExpert expert[NEO_READERS];
    uint64_t human_turns;
    NeoEpisode episode[NEO_EPISODES];
    uint32_t episode_count, episode_cursor;
    float latest[LEO_DIM], novelty;
#ifdef LEO_MYCELIUM
    SleepBank bank;
#endif
} NeoMemory;

#ifdef LEO_MYCELIUM
#define NEO_V2_BYTES offsetof(NeoMemory, bank)
#else
#define NEO_V2_BYTES sizeof(NeoMemory)
#endif

_Static_assert(offsetof(NeoMemory, episode) == sizeof(NeoMemoryV1), "v1 memory prefix");

typedef struct {
    NeoMemory memory;
    float prediction[NEO_SEATS][LEO_DIM];
    float gate[NEO_SEATS];
    float gain;
    unsigned mask, active;
    int legacy, fixed, no_episodes, field_opening, recall_prior, opening;
    uint64_t prior_id;
    uint64_t mute_episode, source[NEO_SEATS];
    float pressure, disagreement;
    FILE *trace;
    uint64_t choices, changed_top, candidates;
    float base_best, voted_best;
    uint16_t base_id, voted_id;
} NeoParliament;

/* This executable owns one body. Tests may swap the owner between calls. */
static NeoParliament *neo_owner;
#ifdef LEO_MYCELIUM
#include "mycelium/voice.h"
static IslandVoice islands;
#endif

static void neo_prediction(const NeoExpert *e, const float *context, float *out) {
    leo_project(e->association, context, out);
    leo_normalize(out, LEO_DIM);
}

typedef enum { NEO_CORPUS, NEO_HUMAN, NEO_REPLAY } NeoExposure;

static void neo_observe(NeoExpert *e, const float *context, const float *target, NeoExposure source) {
    if (leo_norm(context, LEO_DIM) < 0.1f ||
        leo_norm(target, LEO_DIM) < 0.1f || e->observations == UINT64_MAX) return;
    if (source != NEO_REPLAY) e->observations++;
    if (!e->observations) return;
    float rate = 1.0f / (float)(e->observations < 4096 ? e->observations : 4096);
    if (source != NEO_REPLAY) {
        float prediction[LEO_DIM];
        neo_prediction(e, context, prediction);
        float quality = leo_cosine(prediction, target, LEO_DIM);
        e->quality += rate * (quality - e->quality);
    }
    for (int row = 0; row < LEO_DIM; row++)
        for (int col = 0; col < LEO_DIM; col++) {
            float joint = target[row] * context[col];
            e->association[row][col] += rate * (joint - e->association[row][col]);
        }
}

static void neo_advance(float *context, const float *token, int seat) {
    for (int d = 0; d < LEO_DIM; d++)
        context[d] = neo_decay[seat] * context[d] + (1.0f - neo_decay[seat]) * token[d];
    /* Preserve the EMA's magnitude; normalize a copy when reading it. */
}

static void neo_hear_ids(NeoParliament *p, const Leo *leo,
                         const uint16_t *ids, int count, NeoExposure source) {
    float context[NEO_READERS][LEO_DIM] = {{0}};
    for (int i = 0; i < count; i++) {
        if (ids[i] >= leo->model.bpe.vocab) continue;
        const LeoToken *token = &leo->model.bpe.token[ids[i]];
        /* Stable corpus coordinates, shared with every candidate's projection.
         * Heard traces are independent from Leo's mutable adaptation vectors. */
        for (int e = 0; e < NEO_READERS; e++) {
            float query[LEO_DIM];
            memcpy(query, context[e], sizeof query);
            leo_normalize(query, LEO_DIM);
            neo_observe(&p->memory.expert[e], query, token->semantic, source);
            neo_advance(context[e], token->semantic, e);
            if (source == NEO_HUMAN) neo_advance(p->memory.expert[e].heard, token->semantic, e);
        }
    }
}

/* A sleeping body supplies the query. One bank entry can rehearse its
 * original sequence in the continuing readers, at their existing learning rate. */
static int neo_inner_tick(Leo *leo, NeoParliament *p, int consolidate) {
    leo_inner_tick(leo);
    if (!consolidate || leo->inner_ticks % NEO_REPLAY_INTERVAL) return -1;
    int best = -1;
    float best_match = 0.0f;
    for (unsigned i = 0; i < p->memory.episode_count; i++) {
        const NeoEpisode *ep = &p->memory.episode[i];
        if (ep->count < 2) continue;
        float match = 0.5f * (leo_cosine(ep->key, leo->presence, LEO_DIM) +
                              leo_cosine(ep->key, leo->retention, LEO_DIM));
        if (match > best_match) { best_match = match; best = (int)i; }
    }
    if (best >= 0) {
        const NeoEpisode *ep = &p->memory.episode[best];
        neo_hear_ids(p, leo, ep->token, ep->count, NEO_REPLAY);
#ifdef LEO_MYCELIUM
        if (!islands.disabled && p->gain && !p->no_episodes && p->recall_prior)
            sleep_grow(&p->memory.bank, leo, &p->memory, ep);
#endif
    }
    return best;
}

static int neo_bootstrap(NeoParliament *p, const Leo *leo,
                         const uint8_t *text, size_t length) {
    if (length > INT_MAX || length > SIZE_MAX / sizeof(uint16_t)) return 0;
    uint16_t *ids = malloc((length + 1) * sizeof *ids);
    if (!ids) return 0;
    int n = leo_bpe_encode(&leo->model.bpe, text, (int)length, ids, (int)length);
    neo_hear_ids(p, leo, ids, n, NEO_CORPUS);
    free(ids);
    return n > 0;
}

/* Read the bank through Leo's own BPE. The left edge of a retained suffix
 * may be half a word. Ignore it up to the first boundary. */
#define NEO_SURFACE_BYTES (NEO_EPISODE_TOKENS * LEO_TOKEN_BYTES + 1)
static void neo_episode_surface(const Leo *leo, const NeoEpisode *ep, char *out) {
    int skip = ep->truncated;
    for (unsigned i = 0; i < ep->count; i++) {
        const LeoToken *token = &leo->model.bpe.token[ep->token[i]];
        for (unsigned j = 0; j < token->length; j++) {
            uint8_t c = token->bytes[j];
            if (!leo_word_byte(c)) skip = 0;
            *out++ = !skip && leo_word_byte(c) ? (char)tolower(c) : ' ';
        }
    }
    *out = 0;
}

typedef struct {
    char *word;
    uint64_t latest;
    unsigned documents;
    unsigned last_slot;
} NeoCue;

static int neo_cue_compare(const void *left, const void *right) {
    return strcmp(((const NeoCue *)left)->word, ((const NeoCue *)right)->word);
}

/* A recurring word can reopen one seat. Its evidence must occur in two
 * distinct older episodes. Each episode contributes once per word. */
static uint64_t neo_prior_episode(const Leo *leo, const NeoMemory *m, const NeoEpisode *current) {
    if (m->episode_count < 3) return 0;
    char cue_text[NEO_SURFACE_BYTES], older[NEO_SURFACE_BYTES];
    neo_episode_surface(leo, current, cue_text);
    /* Each retained word takes at least three bytes and a separator. */
    size_t capacity = strlen(cue_text) / 4 + 1;
    NeoCue *cues = calloc(capacity, sizeof *cues);
    if (!cues) return 0;
    size_t count = 0;
    char *next = NULL;
    for (char *w = strtok_r(cue_text, " ", &next); w; w = strtok_r(NULL, " ", &next)) {
        size_t size = strlen(w);
        if (size >= 3 && size < LEO_WORD_BYTES && !leo_glyph_stop(w))
            cues[count++].word = w;
    }
    qsort(cues, count, sizeof *cues, neo_cue_compare);
    size_t unique = 0;
    for (size_t i = 0; i < count; i++)
        if (!unique || strcmp(cues[i].word, cues[unique-1].word))
            cues[unique++] = cues[i];
    for (unsigned slot = 0; slot < m->episode_count; slot++) {
        const NeoEpisode *ep = &m->episode[slot];
        if (ep->id >= current->id) continue;
        neo_episode_surface(leo, ep, older);
        for (char *w = strtok_r(older, " ", &next); w; w = strtok_r(NULL, " ", &next)) {
            NeoCue key = {.word = w};
            NeoCue *hit = bsearch(&key, cues, unique, sizeof *cues, neo_cue_compare);
            if (!hit || hit->last_slot == slot + 1) continue;
            hit->last_slot = slot + 1;
            hit->documents++;
            if (ep->id > hit->latest) hit->latest = ep->id;
        }
    }
    uint64_t prior = 0, best_cost = UINT64_MAX;
    for (size_t i = 0; i < unique; i++) {
        const NeoCue *cue = &cues[i];
        if (cue->documents < 2) continue;
        uint64_t cost = (UINT64_C(1) + leo_lexicon_count(&leo->model, cue->word)) * cue->documents;
        if (cost < best_cost || (cost == best_cost && cue->latest > prior)) {
            best_cost = cost;
            prior = cue->latest;
        }
    }
    free(cues);
    return prior;
}

static int neo_opening_complete(const Leo *leo, const uint16_t *history, int count) {
    int started = 0;
    for (int i = 0; i < count; i++) {
        const LeoToken *token = &leo->model.bpe.token[history[i]];
        for (unsigned j = 0; j < token->length; j++) {
            uint8_t c = token->bytes[j];
            if (leo_word_byte(c)) started = 1;
            else if (started && c != '\'' && c != '-') return 1;
        }
    }
    return 0;
}

static void neo_hear_line(NeoParliament *p, const Leo *leo, const char *line) {
    uint16_t ids[LEO_LINE_BYTES];
    int n = leo_bpe_encode(&leo->model.bpe, (const uint8_t *)line,
                           (int)strlen(line), ids, LEO_LINE_BYTES);
    p->prior_id = 0;
#ifdef LEO_MYCELIUM
    islands.sleep.id = 0;
#endif
    if (!n) return;
    neo_hear_ids(p, leo, ids, n, NEO_HUMAN);
    NeoMemory *m = &p->memory;
    if (m->human_turns == UINT64_MAX) return;
    NeoEpisode ep = {.id = ++m->human_turns};
    int start = n > NEO_EPISODE_TOKENS ? n - NEO_EPISODE_TOKENS : 0;
    ep.truncated = start > 0;
    for (int i = start; i < n; i++) {
        const LeoToken *t = &leo->model.bpe.token[ids[i]];
        ep.token[ep.count++] = ids[i];
        float weight = 1.0f / sqrtf(1.0f + t->frequency);
        for (int d = 0; d < LEO_DIM; d++) ep.key[d] += weight * t->semantic[d];
    }
    leo_normalize(ep.key, LEO_DIM);
    float nearest = 0;
    for (unsigned i = 0; i < m->episode_count; i++)
        nearest = fmaxf(nearest, leo_cosine(ep.key, m->episode[i].key, LEO_DIM));
    m->novelty = leo_clamp(1.0f - nearest, 0, 1);
    memcpy(m->latest, ep.key, sizeof ep.key);
    m->episode[m->episode_cursor] = ep;
    m->episode_cursor = (m->episode_cursor + 1) % NEO_EPISODES;
    if (m->episode_count < NEO_EPISODES) m->episode_count++;
    if (p->recall_prior && !p->no_episodes && !p->legacy)
        p->prior_id = neo_prior_episode(leo, m, &ep);
#ifdef LEO_MYCELIUM
    if (!islands.disabled && p->gain && !p->no_episodes && p->recall_prior)
        sleep_wake(&islands.sleep, &m->bank, leo, p, &ep);
#endif
}

static void neo_episode_prediction(const NeoEpisode *ep, const Leo *leo,
                                   const float *query, float *out) {
    float context[LEO_DIM] = {0};
    memset(out, 0, LEO_DIM * sizeof *out);
    for (unsigned i = 0; i < ep->count; i++) {
        const LeoToken *t = &leo->model.bpe.token[ep->token[i]];
        if (i) {
            float match = fmaxf(0, leo_cosine(context, query, LEO_DIM));
            float weight = match * match * match * match / sqrtf(1.0f + t->frequency);
            for (int d = 0; d < LEO_DIM; d++) out[d] += weight * t->semantic[d];
        }
        for (int d = 0; d < LEO_DIM; d++)
            context[d] = 0.5f * context[d] + 0.5f * t->semantic[d];
    }
    leo_normalize(out, LEO_DIM);
}

static void neo_convene(NeoParliament *p, const Leo *leo, const float *query) {
    float disagreement = 0;
    unsigned pairs = 0;
    for (int a = 0; a < NEO_READERS; a++) if (p->gate[a] > 0)
        for (int b = a+1; b < NEO_READERS; b++) if (p->gate[b] > 0) {
            disagreement += 0.5f * (1.0f - leo_cosine(p->prediction[a], p->prediction[b], LEO_DIM));
            pairs++;
        }
    p->disagreement = pairs ? disagreement / (float)pairs : 0;
    p->pressure = leo_clamp(0.45f * leo->chamber[LEO_COMPLEX] +
        0.35f * p->memory.novelty + 0.20f * p->disagreement, 0, 1);
    int budget = p->fixed ? NEO_READERS : 1 + (int)floorf(3.0f * p->pressure + 0.5f);
    float strength[NEO_READERS];
    memcpy(strength, p->gate, sizeof strength);
    memset(p->gate, 0, sizeof p->gate);
    for (int pick = 0; pick < budget; pick++) {
        int best = -1;
        float merit = -1;
        for (int e = 0; e < NEO_READERS; e++) if (strength[e] > 0 && p->gate[e] == 0) {
            float redundancy = 0;
            for (int j = 0; j < NEO_READERS; j++) if (p->gate[j] > 0)
                redundancy = fmaxf(redundancy, leo_cosine(p->prediction[e], p->prediction[j], LEO_DIM));
            float score = strength[e] * (1.0f - 0.5f * redundancy);
            if (score > merit) { best = e; merit = score; }
        }
        if (best < 0) break;
        p->gate[best] = strength[best];
    }
    if (p->no_episodes) return;
    int prior_slot = -1;
    float relevance[NEO_EPISODES] = {0};
    for (unsigned i = 0; i < p->memory.episode_count; i++) {
        const NeoEpisode *ep = &p->memory.episode[i];
        if (ep->id == p->mute_episode || ep->count < 2) continue;
        if (ep->id == p->prior_id) prior_slot = (int)i;
        float match = fmaxf(0, leo_cosine(query, ep->key, LEO_DIM));
        float age = (float)(p->memory.human_turns - ep->id);
        relevance[i] = match * match / (1.0f + 0.10f * age);
    }
    const float threshold = 0.12f + 0.25f * (1.0f - p->pressure);
    for (int pick = 0; pick < budget; pick++) {
        int best = -1;
        float score = threshold;
        if (pick == 0 && prior_slot >= 0) {
            best = prior_slot;
            score = fmaxf(relevance[best], threshold);
        } else {
            for (unsigned i = 0; i < p->memory.episode_count; i++)
                if (relevance[i] > score) { best = i; score = relevance[i]; }
        }
        if (best < 0) break;
        relevance[best] = 0;
        int seat = NEO_READERS + pick;
        const NeoEpisode *ep = &p->memory.episode[best];
        neo_episode_prediction(ep, leo, query, p->prediction[seat]);
        if (leo_norm(p->prediction[seat], LEO_DIM) < 0.1f) continue;
        p->source[seat] = ep->id;
        p->gate[seat] = score * expf(2.0f * score);
    }
}

static void neo_prepare(void *body, const float *intention,
                         const uint16_t *history, int history_n) {
    NeoParliament *p = neo_owner;
    if (!p) return;
    Leo *leo = body;
    p->candidates = 0;
    p->base_best = p->voted_best = -INFINITY;
    p->base_id = p->voted_id = UINT16_MAX;
    memset(p->source, 0, sizeof p->source);
    memset(p->prediction, 0, sizeof p->prediction);
    memset(p->gate, 0, sizeof p->gate);
    p->active = 0;
    p->pressure = p->disagreement = 0;
    p->opening = p->field_opening && !neo_opening_complete(leo, history, history_n);
    if (p->opening) {
#ifdef LEO_MYCELIUM
        island_prepare(&islands, p, leo, history, history_n);
#endif
        return;
    }
    float retrieval[LEO_DIM] = {0};
    for (int e = 0; e < NEO_READERS; e++) {
        float spoken[LEO_DIM] = {0}, context[LEO_DIM], heard[LEO_DIM];
        for (int i = 0; i < history_n; i++)
            if (history[i] < leo->model.bpe.vocab)
                neo_advance(spoken, leo->model.bpe.token[history[i]].semantic, e);
        leo_normalize(spoken, LEO_DIM);
        memcpy(heard, p->memory.expert[e].heard, sizeof heard);
        leo_normalize(heard, LEO_DIM);
        for (int d = 0; d < LEO_DIM; d++)
            context[d] = 0.55f * intention[d] + 0.25f * heard[d] + 0.20f * spoken[d];
        leo_normalize(context, LEO_DIM);
        neo_prediction(&p->memory.expert[e], context, p->prediction[e]);
        p->gate[e] = (p->mask & (1u << e)) && p->memory.expert[e].observations
                   ? expf(2.0f * p->memory.expert[e].quality) : 0.0f;
        if (e == 2)
            for (int d = 0; d < LEO_DIM; d++)
                retrieval[d] = 0.60f * p->memory.latest[d] + 0.25f * intention[d] + 0.15f * spoken[d];
    }
    leo_normalize(retrieval, LEO_DIM);
    if (!p->legacy) neo_convene(p, leo, retrieval);
    float total = 0;
    for (int e = 0; e < NEO_SEATS; e++) {
        total += p->gate[e];
        p->active += p->gate[e] > 0;
    }
    if (total > 0.0f)
        for (int e = 0; e < NEO_SEATS; e++) p->gate[e] /= total;
#ifdef LEO_MYCELIUM
    island_prepare(&islands, p, leo, history, history_n);
#endif
}

static float neo_votes(const NeoParliament *p, const Leo *leo, uint16_t id,
                        float votes[NEO_SEATS]) {
    float sum = 0.0f;
    for (int e = 0; e < NEO_SEATS; e++) {
        votes[e] = leo_cosine(p->prediction[e], leo->model.bpe.token[id].semantic, LEO_DIM);
        sum += p->gate[e] * votes[e];
    }
    return p->gain * sum;
}

static float neo_score(void *body, uint16_t id, const float *vector, float base) {
    (void)vector;
    NeoParliament *p = neo_owner;
    if (!p) return 0.0f;
    float votes[NEO_SEATS];
    float delta = neo_votes(p, body, id, votes);
#ifdef LEO_MYCELIUM
    float extra = island_delta(&islands, p, id);
    float old = sleep_delta(&islands.sleep, &((Leo *)body)->model.bpe.token[id]);
    if (old > 0) { delta += old; islands.sleep.candidates++; }
    if (extra > 0) { delta += extra; islands.supported++; }
#endif
    p->candidates++;
    if (base > p->base_best) { p->base_best = base; p->base_id = id; }
    if (base + delta > p->voted_best) { p->voted_best = base + delta; p->voted_id = id; }
    return delta;
}

static void neo_choice(void *body, uint16_t id) {
    NeoParliament *p = neo_owner;
    if (!p) return;
    float votes[NEO_SEATS];
    float delta = neo_votes(p, body, id, votes);
#ifdef LEO_MYCELIUM
    float old = sleep_delta(&islands.sleep, &((Leo *)body)->model.bpe.token[id]);
    delta += old;
    delta += island_delta(&islands, p, id);
#endif
    p->choices++;
    p->changed_top += p->base_id != p->voted_id;
    if (p->trace) {
        fprintf(p->trace, "{\"choice\":%llu,\"turn\":%llu,\"candidates\":%llu,\"base_top\":%u,"
            "\"voted_top\":%u,\"selected\":%u,\"delta\":%.9g,\"active\":%u,\"pressure\":%.9g,"
            "\"novelty\":%.9g,\"complexity\":%.9g,\"disagreement\":%.9g,\"seats\":[",
            (unsigned long long)p->choices, (unsigned long long)p->memory.human_turns,
            (unsigned long long)p->candidates, p->base_id, p->voted_id, id, delta, p->active,
            p->pressure, p->memory.novelty, ((Leo *)body)->chamber[LEO_COMPLEX], p->disagreement);
        for (int e = 0; e < NEO_SEATS; e++)
            fprintf(p->trace, "%s{\"seat\":%d,\"episode\":%llu,\"gate\":%.9g,\"vote\":%.9g,"
                    "\"contribution\":%.9g}", e ? "," : "", e, (unsigned long long)p->source[e],
                    p->gate[e], votes[e], p->gain * p->gate[e] * votes[e]);
#ifdef LEO_MYCELIUM
        if (p->field_opening && !islands.disabled) {
            fputc(']', p->trace);
            island_trace(&islands, p, id, old);
            fprintf(p->trace, ",\"opening\":%d,\"prior_id\":%llu}\n", p->opening,
                    (unsigned long long)p->prior_id);
            return;
        }
#endif
        if (p->field_opening)
            fprintf(p->trace, "],\"opening\":%d,\"prior_id\":%llu}\n", p->opening,
                    (unsigned long long)p->prior_id);
        else fputs("]}\n", p->trace);
    }
}

/* One snapshot contains Leo's exact body followed by the expert memory.
 * New-path publication prevents overwriting a live Leo or an older experiment.
 * This native-endian format has the same host portability as Leo's body file. */
typedef struct {
    char magic[8];
    uint32_t version, dimension, seats, memory_bytes;
    uint64_t body_bytes, body_hash, memory_hash;
} NeoFooter;

static int neo_memory_valid(const NeoMemory *memory) {
    for (int e = 0; e < NEO_READERS; e++) {
        const NeoExpert *x = &memory->expert[e];
        if (!isfinite(x->quality) || fabsf(x->quality) > 1.001f) return 0;
        for (int d = 0; d < LEO_DIM; d++) {
            if (!isfinite(x->heard[d]) || fabsf(x->heard[d]) > 1.001f) return 0;
            for (int c = 0; c < LEO_DIM; c++)
                if (!isfinite(x->association[d][c]) || fabsf(x->association[d][c]) > 1.001f)
                    return 0;
        }
    }
    if (memory->episode_count > NEO_EPISODES || memory->episode_cursor >= NEO_EPISODES ||
        (memory->episode_count < NEO_EPISODES && memory->episode_cursor != memory->episode_count) ||
        !isfinite(memory->novelty) || memory->novelty < 0 || memory->novelty > 1) return 0;
    for (int d = 0; d < LEO_DIM; d++)
        if (!isfinite(memory->latest[d]) || fabsf(memory->latest[d]) > 1.001f) return 0;
    for (unsigned i = 0; i < memory->episode_count; i++) {
        const NeoEpisode *ep = &memory->episode[i];
        if (!ep->id || ep->id > memory->human_turns || !ep->count ||
            ep->count > NEO_EPISODE_TOKENS || ep->truncated > 1) return 0;
        for (unsigned j = 0; j < i; j++) if (memory->episode[j].id == ep->id) return 0;
        for (int d = 0; d < LEO_DIM; d++)
            if (!isfinite(ep->key[d]) || fabsf(ep->key[d]) > 1.001f) return 0;
    }
    return 1;
}

static int neo_file_hash(FILE *f, uint64_t length, uint64_t *out) {
    uint64_t hash = UINT64_C(1469598103934665603);
    uint8_t buffer[8192];
    if (fseek(f, 0, SEEK_SET)) return 0;
    while (length) {
        size_t n = length < sizeof buffer ? (size_t)length : sizeof buffer;
        if (fread(buffer, 1, n, f) != n) return 0;
        for (size_t i = 0; i < n; i++) { hash ^= buffer[i]; hash *= UINT64_C(1099511628211); }
        length -= n;
    }
    *out = hash;
    return 1;
}

static int neo_save(const Leo *leo, const NeoParliament *p, const char *path) {
    if (!neo_memory_valid(&p->memory) || !leo_state_finite(leo)) return 0;
#ifdef LEO_MYCELIUM
    if (!sleep_valid(&p->memory.bank, p->memory.human_turns, leo->inner_ticks,
                     leo->model.bpe.vocab)) return 0;
#endif
    char directory[1100], staged[1200];
    int n = snprintf(directory, sizeof directory, "%s.stage.XXXXXX", path);
    if (n <= 0 || n >= (int)sizeof directory || !mkdtemp(directory)) return 0;
    snprintf(staged, sizeof staged, "%s/body", directory);
    int ok = leo_save_state(leo, staged);
    FILE *f = ok ? fopen(staged, "r+b") : NULL;
    if (!f) ok = 0;
    if (f) {
        struct stat st;
        NeoFooter footer = {0};
        memcpy(footer.magic, "NEOLEO02", 8);
        footer.version = 2;
        footer.dimension = LEO_DIM;
        footer.seats = NEO_SEATS;
        footer.memory_bytes = NEO_V2_BYTES;
#ifdef LEO_MYCELIUM
        if (p->memory.bank.count) {
            memcpy(footer.magic, "NEOLEO03", 8);
            footer.version = 3;
            footer.memory_bytes = sizeof p->memory;
        }
#endif
        ok = !fstat(fileno(f), &st) && st.st_size > 0;
        if (ok) {
            footer.body_bytes = (uint64_t)st.st_size;
            footer.memory_hash = leo_hash64(&p->memory, footer.memory_bytes);
            ok = neo_file_hash(f, footer.body_bytes, &footer.body_hash) &&
                 fseek(f, 0, SEEK_END) == 0 &&
                 leo_write_block(f, &p->memory, footer.memory_bytes) &&
                 leo_write_block(f, &footer, sizeof footer) &&
                 fflush(f) == 0 && fsync(fileno(f)) == 0;
        }
        if (fclose(f)) ok = 0;
    }
    if (ok && link(staged, path)) ok = 0;
    int saved = errno;
    unlink(staged);
    rmdir(directory);
    errno = saved;
    return ok;
}

static int neo_load(Leo *leo, NeoParliament *p, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    struct stat st;
    NeoFooter footer;
    NeoMemory memory = {0};
    uint64_t hash = 0;
    int ok = !fstat(fileno(f), &st) && st.st_size > (off_t)sizeof footer &&
             !fseek(f, -(long)sizeof footer, SEEK_END) &&
             leo_read_block(f, &footer, sizeof footer);
    if (ok) ok = (
#ifdef LEO_MYCELIUM
                  (footer.version == 3 && !memcmp(footer.magic, "NEOLEO03", 8) &&
                   footer.seats == NEO_SEATS && footer.memory_bytes == sizeof memory) ||
#endif
                  (footer.version == 2 && !memcmp(footer.magic, "NEOLEO02", 8) &&
                   footer.seats == NEO_SEATS && footer.memory_bytes == NEO_V2_BYTES) ||
                  (footer.version == 1 && !memcmp(footer.magic, "NEOLEO01", 8) &&
                   footer.seats == NEO_READERS && footer.memory_bytes == sizeof(NeoMemoryV1))) &&
        footer.dimension == LEO_DIM && (uint64_t)st.st_size > sizeof footer + footer.memory_bytes &&
        footer.body_bytes == (uint64_t)st.st_size - footer.memory_bytes - sizeof footer &&
        neo_file_hash(f, footer.body_bytes, &hash) && hash == footer.body_hash &&
        leo_read_block(f, &memory, footer.memory_bytes) &&
        leo_hash64(&memory, footer.memory_bytes) == footer.memory_hash && neo_memory_valid(&memory);
#ifdef LEO_MYCELIUM
    if (ok && footer.version == 3) {
        LeoStateHeader header;
        ok = memory.bank.count && !fseek(f, 0, SEEK_SET) && leo_read_block(f, &header, sizeof header) &&
             sleep_valid(&memory.bank, memory.human_turns, header.inner_ticks, leo->model.bpe.vocab);
    }
#endif
    fclose(f);
    if (ok) for (unsigned i = 0; i < memory.episode_count; i++)
        for (unsigned t = 0; t < memory.episode[i].count; t++)
            if (memory.episode[i].token[t] >= leo->model.bpe.vocab) ok = 0;
    if (!ok || !leo_load_state(leo, path)) return 0;
#ifdef LEO_MYCELIUM
    islands.sleep.id = 0;
#endif
    p->memory = memory;
    p->prior_id = 0;
    leo_heard_replay(leo);
    /* Expert snapshots already contain the lived bank, including pre-fix rings. */
    return 1;
}

static Leo *neo_birth(const char *corpus_path, NeoParliament *p) {
    size_t length = 0;
    char *corpus = leo_read_file(corpus_path, &length);
    if (!corpus) return NULL;
    Leo *leo = calloc(1, sizeof *leo);
    if (!leo) { free(corpus); return NULL; }
    leo_school_init(&leo->school);
    leo->rng = leo_hash64(corpus, length) ^ UINT64_C(0x4c454f2d414c4956);
    int ok = leo_model_build(leo, (const uint8_t *)corpus, length);
    if (ok) ok = neo_bootstrap(p, leo, (const uint8_t *)corpus, length);
    free(corpus);
    if (!ok) { leo_model_free(&leo->model); free(leo); return NULL; }
    leo_attention_init(leo);
    memcpy(leo->presence, leo->model.origin, sizeof leo->presence);
    memcpy(leo->retention, leo->model.origin, sizeof leo->retention);
    leo_origin_moment(leo);
    leo_mode_update(leo);
    return leo;
}

#ifndef NEO_NO_MAIN
/* School words in current bodies are ASCII. Escape historical bytes as well. */
static void neo_json_string(const char *s) {
    putchar('"');
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') putchar('\\');
        if (*p < 32 || *p > 126) printf("\\u%04x", (unsigned)*p);
        else putchar(*p);
    }
    putchar('"');
}

static int neo_inspect(const char *snapshot, const char *corpus) {
    NeoParliament p = {0};
    Leo *leo = neo_birth(corpus, &p);
    if (!leo) { fprintf(stderr, "neoleo: cannot grow the corpus field\n"); return 1; }
    int ok = neo_load(leo, &p, snapshot);
    if (ok) {
        printf("{\"turns\":%llu,\"human_turns\":%llu,\"inner_ticks\":%llu,\"moments\":%u,",
               (unsigned long long)leo->turns, (unsigned long long)p.memory.human_turns,
               (unsigned long long)leo->inner_ticks, (unsigned)leo->n_moment);
        fputs("\"episodes\":[", stdout);
        for (unsigned j = 0; j < p.memory.episode_count; j++) {
            unsigned slot = (p.memory.episode_cursor + NEO_EPISODES - p.memory.episode_count + j) % NEO_EPISODES;
            printf("%s%llu", j ? "," : "", (unsigned long long)p.memory.episode[slot].id);
        }
#ifdef LEO_MYCELIUM
        fputs("],\"sleeping\":[", stdout);
        for (unsigned i = 0; i < p.memory.bank.count; i++) {
            const SleepTape *t = &p.memory.bank.tape[i];
            printf("%s{\"heard\":%llu,\"anchor\":%llu,\"tick\":%llu}", i ? "," : "",
                   (unsigned long long)t->id, (unsigned long long)t->anchor,
                   (unsigned long long)t->tick);
        }
#endif
        fputs("],\"reader_associations\":[", stdout);
        for (unsigned i = 0; i < NEO_READERS; i++) {
            const NeoExpert *reader = &p.memory.expert[i];
            printf("%s\"%016llx\"", i ? "," : "", (unsigned long long)
                   leo_hash64(reader->association, sizeof reader->association));
        }
        fputs("],\"pending\":", stdout);
        neo_json_string(leo->school.pending);
        fputs(",\"bindings\":{", stdout);
        int printed = 0;
        for (uint32_t i = 0; i < leo->school.n_word; i++) {
            const LeoSchoolWord *word = &leo->school.word[i];
            if (word->glyph < 0) continue;
            if (printed++) putchar(',');
            neo_json_string(word->word);
            putchar(':');
            neo_json_string(LEO_GLYPH_NAME[word->glyph]);
        }
        puts("}}");
        ok = fflush(stdout) == 0 && !ferror(stdout);
    } else {
        fprintf(stderr, "neoleo: snapshot does not match this body or is damaged\n");
    }
    leo_model_free(&leo->model);
    free(leo);
    return ok ? 0 : 1;
}

static int neo_usage(const char *name) {
    fprintf(stderr, "usage: %s inspect SNAPSHOT [--corpus FILE]\n"
                    "       %s [--corpus FILE] [--load SNAPSHOT] [--save NEW_SNAPSHOT]\n"
                    "       [--seed UINT64] [--off] [--mask 0..15] [--trace NEW_JSONL]\n"
                    "       [--fixed] [--no-episodes] [--mute-episode ID] [--idle-before 0..4096]\n"
                    "       [--no-consolidation] [--field-opening | --assembly-002 | --legacy]\n"
#ifdef LEO_MYCELIUM
                    "       [--no-islands | --mute-island ID]\n"
#endif
                    "One input line per turn; EOF saves the requested snapshot.\n", name, name);
    return 2;
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "inspect")) {
        if (argc == 3) return neo_inspect(argv[2], "leo.txt");
        if (argc == 5 && !strcmp(argv[3], "--corpus")) return neo_inspect(argv[2], argv[4]);
        return neo_usage(argv[0]);
    }
    const char *corpus = "leo.txt", *input = NULL, *output = NULL, *trace = NULL;
    uint64_t seed = 0;
    unsigned idle_before = 0;
    int seeded = 0;
    int route_set = 0, consolidate = 1;
    NeoParliament parliament = {.gain = NEO_GAIN, .mask = 15, .field_opening = 1, .recall_prior = 1};
    for (int i = 1; i < argc; i++) {
#ifdef LEO_MYCELIUM
        if (!strcmp(argv[i], "--no-islands")) {
            if (islands.muted) return neo_usage(argv[0]);
            islands.disabled = 1;
            continue;
        }
        if (!strcmp(argv[i], "--mute-island")) {
            if (islands.disabled || i+1 >= argc) return neo_usage(argv[0]);
            char *end;
            errno = 0;
            const char *arg = argv[++i];
            islands.muted = strtoull(arg, &end, 10);
            if (errno || !isdigit((unsigned char)*arg) || *end || !islands.muted)
                return neo_usage(argv[0]);
            continue;
        }
#endif
        if (!strcmp(argv[i], "--off")) { parliament.gain = 0; continue; }
        if (!strcmp(argv[i], "--field-opening") || !strcmp(argv[i], "--assembly-002") ||
            !strcmp(argv[i], "--legacy")) {
            if (route_set) return neo_usage(argv[0]);
            route_set = 1;
            parliament.recall_prior = 0;
            parliament.legacy = !strcmp(argv[i], "--legacy");
            parliament.field_opening = !strcmp(argv[i], "--field-opening");
            continue;
        }
        if (!strcmp(argv[i], "--no-consolidation")) { consolidate = 0; continue; }
        if (!strcmp(argv[i], "--fixed")) { parliament.fixed = 1; continue; }
        if (!strcmp(argv[i], "--no-episodes")) { parliament.no_episodes = 1; continue; }
        if (i + 1 >= argc) return neo_usage(argv[0]);
        const char *arg = argv[++i];
        if (!strcmp(argv[i-1], "--corpus")) corpus = arg;
        else if (!strcmp(argv[i-1], "--load")) input = arg;
        else if (!strcmp(argv[i-1], "--save")) output = arg;
        else if (!strcmp(argv[i-1], "--trace")) trace = arg;
        else if (!strcmp(argv[i-1], "--seed") || !strcmp(argv[i-1], "--mask") ||
                 !strcmp(argv[i-1], "--mute-episode") || !strcmp(argv[i-1], "--idle-before")) {
            char *end;
            errno = 0;
            unsigned long long value = strtoull(arg, &end, 10);
            if (errno || !*arg || *arg == '-' || *end) return neo_usage(argv[0]);
            if (!strcmp(argv[i-1], "--mask")) {
                if (value > 15) return neo_usage(argv[0]);
                parliament.mask = (unsigned)value;
            } else if (!strcmp(argv[i-1], "--idle-before")) {
                if (value > 4096) return neo_usage(argv[0]);
                idle_before = (unsigned)value;
            } else if (!strcmp(argv[i-1], "--mute-episode")) {
                if (!value) return neo_usage(argv[0]);
                parliament.mute_episode = value;
            } else { seed = (uint64_t)value; seeded = 1; }
        } else return neo_usage(argv[0]);
    }
    if (output) {
        struct stat existing;
        if (!lstat(output, &existing) || errno != ENOENT) {
            fprintf(stderr, "neoleo: snapshot destination must be a new path: %s\n", output);
            return 1;
        }
    }
    if (trace) {
        int fd = open(trace, O_WRONLY | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);
        if (fd < 0) { perror("neoleo trace"); return 1; }
        parliament.trace = fdopen(fd, "w");
        if (!parliament.trace) { close(fd); perror("neoleo trace"); return 1; }
    }
    Leo *leo = neo_birth(corpus, &parliament);
    if (!leo) { fprintf(stderr, "neoleo: cannot grow the corpus field\n"); return 1; }
    if (input && !neo_load(leo, &parliament, input)) {
        fprintf(stderr, "neoleo: snapshot does not match this body or is damaged\n");
        leo_model_free(&leo->model); free(leo); return 1;
    }
    if (seeded) leo->rng = seed;
    neo_owner = &parliament;
    unsigned replay_count[NEO_EPISODES] = {0};
    for (unsigned tick = 0; tick < idle_before; tick++) {
        int slot = neo_inner_tick(leo, &parliament, consolidate && !route_set);
        if (slot >= 0) replay_count[slot]++;
    }
    for (unsigned i = 0; i < parliament.memory.episode_count; i++)
        if (replay_count[i]) fprintf(stderr, "neoleo: consolidated episode=%llu replays=%u\n",
            (unsigned long long)parliament.memory.episode[i].id, replay_count[i]);
    char line[LEO_LINE_BYTES], reply[LEO_LINE_BYTES];
    int status = 0;
    while (fgets(line, sizeof line, stdin)) {
        size_t length = strlen(line);
        if (length && line[length-1] != '\n' && !feof(stdin)) {
            fprintf(stderr, "neoleo: input line exceeds %d bytes\n", LEO_LINE_BYTES-2);
            status = 1; break;
        }
        while (length && (line[length-1] == '\n' || line[length-1] == '\r')) line[--length] = 0;
        if (!length) continue;
        neo_hear_line(&parliament, leo, line);
        leo_respond(leo, line, reply, sizeof reply);
        puts(reply);
        fflush(stdout);
    }
    if (ferror(stdin) || ferror(stdout)) status = 1;
    if (!status && output && !neo_save(leo, &parliament, output)) {
        fprintf(stderr, "neoleo: cannot publish new snapshot %s: %s\n", output, strerror(errno));
        status = 1;
    }
    fprintf(stderr, "neoleo: choices=%llu changed_top=%llu human_turns=%llu\n",
            (unsigned long long)parliament.choices,
            (unsigned long long)parliament.changed_top,
            (unsigned long long)parliament.memory.human_turns);
    if (parliament.trace && fclose(parliament.trace)) status = 1;
    neo_owner = NULL;
    leo_model_free(&leo->model);
    free(leo);
    return status;
}
#endif

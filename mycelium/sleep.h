/* One replay keeps two separate heard tapes. The dictionary belongs to a
 * single tape and can always be rebuilt from its bytes. No sampled speech
 * or prospective SPA attempt enters this store. */
#ifndef LEO_ISLAND_SLEEP_H
#define LEO_ISLAND_SLEEP_H

typedef struct {
    char bytes[SLEEP_BYTES];
    uint16_t word[SLEEP_BYTES];
    unsigned n;
} SleepWords;

typedef struct {
    SleepWords words;
    uint64_t id, tick;
    char cue[LEO_WORD_BYTES], prefix[LEO_WORD_BYTES];
    uint16_t history[4];
    IslandSupport support;
    unsigned candidates;
} SleepVoice;

/* A local id is the byte offset of the first occurrence of a whole word.
 * UINT16_MAX is a hard boundary. island_lookup excludes it from support. */
_Static_assert(SLEEP_BYTES < UINT16_MAX, "local word offsets");
static uint16_t sleep_id(const SleepWords *w, const char *word) {
    for (unsigned i = 0; i < w->n; ++i)
        if (w->word[i] != UINT16_MAX && !strcmp(w->bytes + w->word[i], word))
            return w->word[i];
    return UINT16_MAX;
}

static void sleep_read(SleepWords *w, const Leo *leo, const uint16_t *ids,
                       unsigned count, int skip) {
    unsigned pos = 0, start = 0;
    w->n = 0;
    for (unsigned i = 0; i <= count; ++i) {
        const LeoToken *t = i < count ? &leo->model.bpe.token[ids[i]] : NULL;
        for (unsigned j = 0; j < (t ? t->length : 1); ++j) {
            uint8_t c = t ? t->bytes[j] : 0;
            if (leo_word_byte(c)) {
                if (!skip) w->bytes[pos++] = (char)tolower(c);
                continue;
            }
            skip = 0;
            int boundary = c == '.' || c == '!' || c == '?';
            if (pos > start) {
                if (pos - start < LEO_WORD_BYTES) {
                    w->bytes[pos++] = 0;
                    uint16_t id = sleep_id(w, w->bytes + start);
                    w->word[w->n++] = id == UINT16_MAX ? (uint16_t)start : id;
                } else boundary = 1;
                start = pos;
            }
            if (boundary && w->n && w->word[w->n-1] != UINT16_MAX)
                w->word[w->n++] = UINT16_MAX;
        }
    }
}

/* Find the least frequent shared word in Leo's corpus. */
static const char *sleep_overlap(const Leo *leo, const SleepWords *a,
                                 const SleepWords *b, uint64_t *cost) {
    const char *best = NULL;
    *cost = UINT64_MAX;
    for (unsigned i = 0; i < a->n; ++i) {
        if (a->word[i] == UINT16_MAX) continue;
        const char *s = a->bytes + a->word[i];
        if (strlen(s) < 3 || leo_glyph_stop(s) || sleep_id(b, s) == UINT16_MAX) continue;
        uint64_t freq = leo_lexicon_count(&leo->model, s);
        if (freq < *cost) { *cost = freq; best = s; }
    }
    return best;
}

/* Oldest rehearsal leaves first. Refreshing one source costs no new slot. */
static void sleep_keep(SleepBank *bank, const NeoEpisode *ep, uint64_t anchor, uint64_t tick) {
    unsigned slot = 0;
    int existing = 0;
    for (unsigned i = 0; i < bank->count; ++i) {
        if (bank->tape[i].id == ep->id) { slot = i; existing = 1; break; }
        if (bank->tape[i].tick < bank->tape[slot].tick) slot = i;
    }
    if (!existing && bank->count < SLEEP_CAPACITY) slot = bank->count++;
    SleepTape *t = &bank->tape[slot];
    memset(t, 0, sizeof *t);
    t->id = ep->id;
    t->anchor = anchor;
    t->tick = tick;
    t->count = ep->count;
    t->truncated = ep->truncated;
    memcpy(t->token, ep->token, ep->count * sizeof *ep->token);
}

static void sleep_grow(SleepBank *bank, const Leo *leo, const NeoMemory *m,
                       const NeoEpisode *anchor) {
    SleepWords a, b;
    sleep_read(&a, leo, anchor->token, anchor->count, anchor->truncated);
    const NeoEpisode *peer = NULL;
    uint64_t best = UINT64_MAX;
    for (unsigned i = 0; i < m->episode_count; i++) {
        const NeoEpisode *ep = &m->episode[i];
        if (ep->id == anchor->id || ep->count < 2) continue;
        sleep_read(&b, leo, ep->token, ep->count, ep->truncated);
        uint64_t cost;
        if (sleep_overlap(leo, &a, &b, &cost) &&
            (cost < best || (cost == best && peer && ep->id > peer->id))) {
            best = cost;
            peer = ep;
        }
    }
    sleep_keep(bank, anchor, anchor->id, leo->inner_ticks);
    if (peer) sleep_keep(bank, peer, anchor->id, leo->inner_ticks);
}

/* Only a tape that has left the hearing ring can return through this path.
 * Elect once per turn. Withdrawal leaves the other votes untouched. */
static void sleep_wake(SleepVoice *v, const SleepBank *bank, const Leo *leo,
                       const NeoParliament *p, const NeoEpisode *current) {
    v->id = 0;
    if (!bank->count) return;
    SleepWords heard, old = {0};
    sleep_read(&heard, leo, current->token, current->count, current->truncated);
    uint64_t best = UINT64_MAX;
    for (unsigned i = 0; i < bank->count; i++) {
        const SleepTape *t = &bank->tape[i];
        if (t->id >= current->id || current->id - t->id < NEO_EPISODES) continue;
        sleep_read(&old, leo, t->token, t->count, t->truncated);
        uint64_t cost;
        const char *cue = sleep_overlap(leo, &heard, &old, &cost);
        if (!cue || cost > best || (cost == best && t->id <= v->id)) continue;
        best = cost;
        v->words = old;
        v->id = t->id;
        v->tick = t->tick;
        strcpy(v->cue, cue);
    }
    if (v->id == p->mute_episode) v->id = 0;
}

static void sleep_prepare(SleepVoice *v, const Leo *leo, const uint16_t *history, int n) {
    unsigned len = 0, used = 0;
    for (int i = 0; i < n; i++) {
        const LeoToken *t = &leo->model.bpe.token[history[i]];
        for (unsigned j = 0; j < t->length; ++j) {
            uint8_t c = t->bytes[j];
            if (leo_word_byte(c)) {
                if (len + 1 >= sizeof v->prefix) return;
                v->prefix[len++] = (char)tolower(c);
            } else if (len) {
                v->prefix[len] = 0;
                uint16_t id = sleep_id(&v->words, v->prefix);
                if (id == UINT16_MAX) used = 0;
                else {
                    if (used == 4) {
                        memmove(v->history, v->history + 1, 3 * sizeof *v->history);
                        used--;
                    }
                    v->history[used++] = id;
                }
                len = 0;
            }
            if (c == '.' || c == '!' || c == '?') used = len = 0;
        }
    }
    v->prefix[len] = 0;
    v->support = island_support(v->words.word, v->words.n, v->history, used);
}

/* Project a local continuation onto a candidate already admitted by Leo.
 * Require the whole spelling, including any open BPE prefix. */
static float sleep_delta(const SleepVoice *v, const LeoToken *token) {
    if (!v->support.total) return 0;
    char word[LEO_WORD_BYTES];
    strcpy(word, v->prefix);
    size_t n = strlen(word);
    int closed = 0;
    for (unsigned i = 0; i < token->length; i++) {
        uint8_t c = token->bytes[i];
        if (!leo_word_byte(c)) {
            if (n) { closed = 1; break; }
            if (!isspace(c)) return 0;
            continue;
        }
        if (n + 1 >= sizeof word) return 0;
        word[n++] = (char)tolower(c);
    }
    if (!closed) return 0;
    word[n] = 0;
    uint16_t id = sleep_id(&v->words, word);
    if (id == UINT16_MAX) return 0;
    return 2.0f * island_count(&v->support, id) / (float)v->support.total;
}
#endif

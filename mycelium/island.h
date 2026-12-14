/* Netta's conditional continuation law over a single Leo BPE tape.
 * The episode owns the bytes. This view lasts for one token choice. */
#ifndef LEO_ISLAND_H
#define LEO_ISLAND_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    const uint16_t *tape;
    size_t length;
    const uint16_t *suffix;
    unsigned depth;
    unsigned total;
    uint16_t first, veto;
    int branched;
} IslandSupport;

/* Count only within one episode. A match at the very end has no future. */
static IslandSupport island_lookup(const uint16_t *tape, size_t length,
                                    const uint16_t *history, unsigned n,
                                    unsigned max_depth, uint16_t veto) {
    for (unsigned d = n < max_depth ? n : max_depth; d; --d) {
        IslandSupport s = {.tape=tape, .length=length, .suffix=history+n-d,
                           .depth=d, .veto=veto};
        for (size_t i = d; i < length; ++i) {
            if (tape[i] == UINT16_MAX || tape[i] == veto ||
                memcmp(tape+i-d, s.suffix, d*sizeof *tape)) continue;
            if (!s.total) s.first = tape[i];
            else if (s.first != tape[i]) s.branched = 1;
            ++s.total;
        }
        if (s.total) return s;
    }
    return (IslandSupport){.veto=veto};
}

/* K=1. Reconstruct the preceding rail from the actual sentence, even if
 * the island just woke. After following a singleton, close the next forced
 * continuation locally and look for a shorter shared suffix. When none
 * branches this island is silent. The rest of Leo can still choose that word. */
static IslandSupport island_support(const uint16_t *tape, size_t length,
                                     const uint16_t *history, unsigned n) {
    IslandSupport now = island_lookup(tape, length, history, n, 3, UINT16_MAX);
    if (!now.total || now.branched || n < 2) return now;
    IslandSupport last = island_lookup(tape, length, history, n-1, 3, UINT16_MAX);
    if (!last.total || last.branched || last.first != history[n-1]) return now;
    return island_lookup(tape, length, history, n, now.depth-1, now.first);
}

static unsigned island_count(const IslandSupport *s, uint16_t id) {
    if (!s->total || id == s->veto) return 0;
    if (!s->branched) return s->first == id ? s->total : 0;
    unsigned count = 0;
    for (size_t i = s->depth; i < s->length; ++i)
        if (s->tape[i] == id &&
            !memcmp(s->tape+i-s->depth, s->suffix, s->depth*sizeof *s->tape)) ++count;
    return count;
}
#endif

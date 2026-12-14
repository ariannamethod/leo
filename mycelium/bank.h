/* Native v3 extension. All records come exclusively from human hearing. */
#ifndef LEO_ISLAND_BANK_H
#define LEO_ISLAND_BANK_H
#define SLEEP_CAPACITY 64
#define SLEEP_BYTES (NEO_EPISODE_TOKENS * LEO_TOKEN_BYTES + 1)

typedef struct {
    uint64_t id, anchor, tick;
    uint16_t count, truncated, token[NEO_EPISODE_TOKENS];
} SleepTape;

typedef struct {
    SleepTape tape[SLEEP_CAPACITY];
    unsigned count;
} SleepBank;

static int sleep_valid(const SleepBank *bank, uint64_t turns, uint64_t ticks, unsigned vocab) {
    if (bank->count > SLEEP_CAPACITY) return 0;
    for (unsigned i = 0; i < bank->count; i++) {
        const SleepTape *t = &bank->tape[i];
        if (!t->id || t->id > turns || !t->anchor || t->anchor > turns ||
            !t->tick || t->tick > ticks || t->tick % NEO_REPLAY_INTERVAL || t->truncated > 1 ||
            t->count < 2 || t->count > NEO_EPISODE_TOKENS) return 0;
        for (unsigned j = 0; j < i; j++) if (bank->tape[j].id == t->id) return 0;
        for (unsigned j = 0; j < t->count; j++) if (t->token[j] >= vocab) return 0;
    }
    return 1;
}
#endif

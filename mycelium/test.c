#define NEO_NO_MAIN
#define LEO_MYCELIUM
#include "../neoleo.c"
#include <assert.h>

static void support_test(void) {
    const uint16_t tape[] = {1,2,3,4,5,3,9,3,9,3,8};
    const uint16_t h[] = {1,2,3};
    IslandSupport s = island_support(tape, 11, h, 3);
    /* 1,2 forced 3. Now 1,2,3 -> 4, so descend until 4 has a rival. */
    assert(s.depth == 1 && s.veto == 4 && s.total == 3);
    assert(island_count(&s, 4) == 0 && island_count(&s, 9) == 2);
    assert(island_count(&s, 8) == 1 && island_count(&s, 7) == 0);
    s = island_support(tape, 5, h, 3);
    assert(s.veto == 4 && !s.total);
    s = island_support(tape, 11, h, 1);
    assert(s.depth == 1 && s.total == 1 && island_count(&s, 2) == 1);
    s = island_support(tape, 11, NULL, 0);
    assert(!s.total);
    const uint16_t absent[] = {8};
    assert(!island_support(tape, 11, absent, 1).total);
    const uint16_t fork[] = {1,2,3,4,1,2,3,5};
    s = island_support(fork, 8, h, 3);
    assert(s.depth == 3 && s.total == 2 && s.branched && s.veto == UINT16_MAX);
    const uint16_t zero[] = {1,2,3,0,3,6};
    s = island_support(zero, 6, h, 3);
    assert(!s.veto && island_count(&s, 6) == 1 && !island_count(&s, 0));
}

static void voices_test(void) {
    NeoParliament p = {.field_opening=1, .gain=NEO_GAIN};
    IslandVoice voice = {0};
    p.memory.human_turns = 34;
    p.memory.episode_count = NEO_EPISODES;
    for (unsigned i=0; i < NEO_EPISODES; ++i)
        p.memory.episode[i] = (NeoEpisode){.id=i+3, .count=2, .token={1,2}};
    p.memory.episode[2].token[1] = 7;
    p.memory.episode[31].token[1] = 8;
    /* Two identical lives have different addresses. The last seat is
     * today's line and must never supply an island vote. */
    for (int i=0; i<4; i++) {
        p.source[NEO_READERS+i] = i==3 ? 34 : (uint64_t)i+3;
        p.gate[NEO_READERS+i] = 0.25f;
    }
    const uint16_t h[] = {1};
    NeoMemory before = p.memory;
    island_prepare(&voice, &p, h, 1);
    assert(island_delta(&voice,&p,2) == 1.0f);
    assert(island_delta(&voice,&p,7) == 0.5f);
    assert(island_delta(&voice,&p,8) == 0.0f);
    voice.muted = 3;
    island_prepare(&voice,&p,h,1);
    assert(island_delta(&voice,&p,2) == 0.5f);
    assert(island_delta(&voice,&p,7) == 0.5f);
    p.opening = 1;
    island_prepare(&voice,&p,h,1);
    assert(!island_delta(&voice,&p,2));
    p.opening = 0;
    voice.disabled = 1;
    island_prepare(&voice,&p,h,1);
    assert(!island_delta(&voice,&p,2));
    assert(!memcmp(&p.memory,&before,sizeof before));
}

static void saved_bank_test(void) {
    char dir[] = "/tmp/leo-islands-XXXXXX";
    assert(mkdtemp(dir));
    char corpus[128], snapshot[128];
    snprintf(corpus, sizeof corpus, "%s/corpus", dir);
    snprintf(snapshot, sizeof snapshot, "%s/spore", dir);
    FILE *f = fopen(corpus, "w");
    assert(f);
    for (int i=0; i<12; ++i) fputs("Leo is here. The house is warm. The bell rings. ", f);
    assert(fclose(f) == 0);
    NeoParliament p = {.gain=NEO_GAIN, .mask=15, .field_opening=1, .recall_prior=1};
    Leo *leo = neo_birth(corpus, &p);
    assert(leo);
    for (int i=0; i<34; ++i) neo_hear_line(&p, leo, "The house is warm. The bell rings.");
    assert(p.memory.episode_count == 32 && p.memory.episode_cursor == 2);
    for (int i=0; i<32; ++i) neo_inner_tick(leo, &p, 1);
    assert(neo_save(leo, &p, snapshot));
    NeoMemory before = p.memory;
    neo_hear_line(&p, leo, "The bell rings.");
    assert(neo_load(leo, &p, snapshot));
    assert(!memcmp(&before, &p.memory, sizeof before));
    NeoEpisode *ep = &p.memory.episode[2];
    assert(ep->id == 3 && ep->count > 1);
    p.source[NEO_READERS] = ep->id;
    p.gate[NEO_READERS] = 1;
    IslandVoice voice = {0};
    island_prepare(&voice, &p, ep->token, 1);
    assert(island_delta(&voice, &p, ep->token[1]) > 0);
    neo_hear_line(&p, leo, "The bell rings.");
    island_prepare(&voice, &p, ep->token, 1);
    assert(voice.seat[NEO_READERS].total == 0);
    leo_model_free(&leo->model);
    free(leo);
    unlink(snapshot); unlink(corpus); rmdir(dir);
}

int main(void) {
    support_test();
    voices_test();
    saved_bank_test();
    puts("Island support, exits, independent histories, opening and silence passed.");
    return 0;
}

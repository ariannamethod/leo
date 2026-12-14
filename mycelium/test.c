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
    island_prepare(&voice, &p, NULL, h, 1);
    assert(island_delta(&voice,&p,2) == 1.0f);
    assert(island_delta(&voice,&p,7) == 0.5f);
    assert(island_delta(&voice,&p,8) == 0.0f);
    voice.muted = 3;
    island_prepare(&voice,&p,NULL,h,1);
    assert(island_delta(&voice,&p,2) == 0.5f);
    assert(island_delta(&voice,&p,7) == 0.5f);
    p.opening = 1;
    island_prepare(&voice,&p,NULL,h,1);
    assert(!island_delta(&voice,&p,2));
    p.opening = 0;
    voice.disabled = 1;
    island_prepare(&voice,&p,NULL,h,1);
    assert(!island_delta(&voice,&p,2));
    assert(!memcmp(&p.memory,&before,sizeof before));
}

/* Two admitted candidates with a known margin. Exercise the same score
 * hook as the mouth independently of corpus sampling and libm rounding. */
static void margin_test(Leo *leo) {
    NeoParliament p = {.field_opening=1, .gain=NEO_GAIN};
    p.memory.human_turns = 2;
    p.memory.episode_count = 1;
    p.memory.episode[0] = (NeoEpisode){.id=1, .count=2, .token={' ', 'b'}};
    p.source[NEO_READERS] = 1;
    p.gate[NEO_READERS] = 0.5f;
    neo_owner = &p;
    const uint16_t h[] = {' '};
    for (int quiet = 0; quiet <= 1; ++quiet) {
        islands.muted = quiet;
        island_prepare(&islands, &p, leo, h, 1);
        p.base_best = p.voted_best = -INFINITY;
        neo_score(leo, 'a', NULL, 0.5f);
        neo_score(leo, 'b', NULL, 0);
        assert(p.base_id == 'a' && p.voted_id == (quiet ? 'a' : 'b'));
    }
    islands.muted = 0;
    neo_owner = NULL;
}

static void word_test(Leo *leo) {
    const uint16_t ids[] = {'x','x',' ','T','h','e',' ','b','e','l','l','.',
                            'T','h','e',' ','d','o','o','r','.'};
    SleepVoice v = {0};
    sleep_read(&v.words, leo, ids, sizeof ids / sizeof *ids, 1);
    assert(sleep_id(&v.words, "xx") == UINT16_MAX);
    assert(v.words.n == 6 && v.words.word[0] == v.words.word[3]);
    const uint16_t history[] = {'t','h','e',' ','b','e'};
    sleep_prepare(&v, leo, history, 6);
    LeoToken last = {.length=3, .bytes="ll "};
    assert(v.support.total == 2 && sleep_delta(&v, &last) == 1);
    last.length = 2;  /* The next BPE piece might still extend bell. */
    assert(!sleep_delta(&v, &last));
    last.length = 3;
    last.bytes[1] = 't';
    assert(!sleep_delta(&v, &last));
    const uint16_t end[] = {'b','e','l','l',' '};
    sleep_prepare(&v, leo, end, 5);
    assert(!v.support.total);
    /* A forced exit cannot count a sentence boundary as an alternative. */
    const uint16_t closed[] = {1,2,3,2,UINT16_MAX};
    assert(!island_support(closed, 5, closed, 2).total);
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
    margin_test(leo);
    word_test(leo);
    for (int i=0; i<34; ++i) neo_hear_line(&p, leo, "The house is warm. The bell rings.");
    assert(p.memory.episode_count == 32 && p.memory.episode_cursor == 2);
    for (int i=0; i<32; ++i) neo_inner_tick(leo, &p, 1);
    SleepBank *bank = &p.memory.bank;
    assert(bank->count == 2 && bank->tape[0].id == 33 && bank->tape[1].id == 34);
    assert(bank->tape[1].anchor == 33 && bank->tape[0].tick == 32);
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
    island_prepare(&voice, &p, leo, ep->token, 1);
    assert(island_delta(&voice, &p, ep->token[1]) > 0);
    neo_hear_line(&p, leo, "The bell rings.");
    island_prepare(&voice, &p, leo, ep->token, 1);
    assert(voice.seat[NEO_READERS].total == 0);
    for (int i=0; i<31; ++i) neo_hear_line(&p, leo, "Leo is here.");
    assert(!islands.sleep.id);
    neo_hear_line(&p, leo, "The house is warm.");
    assert(islands.sleep.id == 34);
    const uint16_t h[] = {'t','h','e',' '};
    island_prepare(&islands, &p, leo, h, 4);
    LeoToken house = {.length=6, .bytes="house "};
    assert(sleep_delta(&islands.sleep, &house) == 1);
    islands.muted = 34;
    island_prepare(&islands, &p, leo, h, 4);
    assert(!sleep_delta(&islands.sleep, &house));
    islands.muted = 0;
    p.opening = 1;
    island_prepare(&islands, &p, leo, h, 4);
    assert(!sleep_delta(&islands.sleep, &house));
    p.opening = 0;
    assert(sleep_valid(bank, 67, 32, leo->model.bpe.vocab));
    bank->tape[0].token[0] = leo->model.bpe.vocab;
    assert(!sleep_valid(bank, 67, 32, leo->model.bpe.vocab));
    assert(neo_load(leo, &p, snapshot));
    for (unsigned i=1; i<=SLEEP_CAPACITY; ++i) {
        NeoEpisode item = {.id=34+i, .count=2, .token={'a','b'}};
        sleep_keep(bank, &item, item.id, (i+1)*32);
    }
    assert(bank->count == SLEEP_CAPACITY);
    for (unsigned i=0; i<SLEEP_CAPACITY; ++i) assert(bank->tape[i].id > 34);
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

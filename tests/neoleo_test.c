#define NEO_NO_MAIN
#include "../neoleo.c"
#include <assert.h>

static void finish(Leo *leo) {
    leo_model_free(&leo->model);
    free(leo);
}

static void directional_learning(void) {
    NeoExpert e = {0};
    float previous[LEO_DIM] = {1}, actual[LEO_DIM] = {0}, prediction[LEO_DIM];
    actual[1] = 1;
    neo_prediction(&e, previous, prediction);
    assert(prediction[1] == 0);
    neo_observe(&e, previous, actual, NEO_HUMAN);
    neo_prediction(&e, previous, prediction);
    assert(prediction[1] > 0.99f && prediction[0] == 0);
    /* Reversing a transition must not silently learn its reverse. */
    neo_prediction(&e, actual, prediction);
    assert(leo_dot(prediction, prediction, LEO_DIM) == 0);
    assert(e.observations == 1);
}

static void independent_votes(void) {
    NeoParliament p = {.gain=NEO_GAIN, .mask=15};
    Leo *leo = calloc(1, sizeof *leo);
    assert(leo);
    leo->model.bpe.vocab = 2;
    leo->model.bpe.token[0].semantic[0] = 1;
    leo->model.bpe.token[1].semantic[1] = 1;
    for (int e=0; e<NEO_SEATS; e++) {
        p.prediction[e][e % 2] = 1;
        p.gate[e] = 1.0f/NEO_SEATS;
    }
    neo_owner = &p;
    float votes[NEO_SEATS];
    float all = neo_votes(&p, leo, 0, votes);
    assert(votes[0] == 1 && votes[1] == 0 && votes[2] == 1 && votes[3] == 0);
    p.gate[0] = 0;
    assert(neo_votes(&p, leo, 0, votes) < all);
    /* The intervention must be capable of reversing the chosen ranking. */
    p.base_best = p.voted_best = -INFINITY;
    for (int e=0; e<NEO_SEATS; e++) {
        p.prediction[e][0]=0; p.prediction[e][1]=1; p.gate[e]=1.0f/NEO_SEATS;
    }
    neo_score(leo, 0, NULL, 1.0f);
    neo_score(leo, 1, NULL, 0.5f);
    assert(p.base_id == 0 && p.voted_id == 1);
    p.gain=0;
    assert(neo_score(leo, 1, NULL, 0.5f) == 0);
    free(leo);
    neo_owner=NULL;
}

static void assembly_test(void) {
    NeoParliament p = {.gain=NEO_GAIN,.mask=15,.no_episodes=1};
    Leo *leo = calloc(1, sizeof *leo);
    assert(leo);
    float intent[LEO_DIM]={1}, votes[NEO_SEATS];
    for (int e=0; e<NEO_READERS; e++) {
        p.memory.expert[e].observations=1;
        p.memory.expert[e].association[0][0]=1;
    }
    neo_owner=&p;
    neo_prepare(leo,intent,NULL,0); assert(p.active==1);
    leo->chamber[LEO_COMPLEX]=1;
    neo_prepare(leo,intent,NULL,0); assert(p.active==2);
    p.memory.novelty=1;
    neo_prepare(leo,intent,NULL,0); assert(p.active==3);
    for (int e=0; e<NEO_READERS; e++) {
        p.memory.expert[e].association[0][0]=0;
        p.memory.expert[e].association[e][0]=1;
    }
    neo_prepare(leo,intent,NULL,0); assert(p.active==4);
    p.no_episodes=0;
    leo->model.bpe.vocab=2;
    leo->model.bpe.token[0].semantic[0]=1;
    leo->model.bpe.token[1].semantic[1]=1;
    p.memory.episode_count=p.memory.episode_cursor=4;
    p.memory.human_turns=4;
    p.memory.latest[0]=1;
    for (int i=0; i<4; i++) {
        NeoEpisode *ep=&p.memory.episode[i];
        ep->id=i+1; ep->count=2; ep->key[0]=1; ep->token[1]=1;
    }
    neo_prepare(leo,intent,NULL,0); assert(p.active==8);
    p.mask=0;
    p.memory.episode_count=p.memory.episode_cursor=1;
    neo_prepare(leo,intent,NULL,0);
    assert(p.active==1 && p.source[NEO_READERS]==1);
    assert(neo_votes(&p,leo,1,votes)>0.74f && neo_votes(&p,leo,0,votes)==0);
    NeoMemory before=p.memory;
    p.mute_episode=1;
    neo_prepare(leo,intent,NULL,0);
    assert(p.active==0 && neo_votes(&p,leo,1,votes)==0);
    assert(!memcmp(&before,&p.memory,sizeof before));
    neo_owner=NULL;
    free(leo);
}

static void bank_test(Leo *leo) {
    NeoParliament p={0};
    for (int i=0; i<NEO_EPISODES+5; i++) neo_hear_line(&p,leo,"The bell is quiet.");
    assert(p.memory.episode_count==NEO_EPISODES && p.memory.episode_cursor==5);
    assert(p.memory.episode[0].id==NEO_EPISODES+1 && p.memory.novelty<0.00001f);
    char line[LEO_LINE_BYTES];
    memset(line,'x',sizeof line-1); line[sizeof line-1]=0;
    neo_hear_line(&p,leo,line);
    assert(p.memory.episode[5].truncated && p.memory.episode[5].count==NEO_EPISODE_TOKENS);
    assert(neo_memory_valid(&p.memory));
    p.memory.episode[5].count++;
    assert(!neo_memory_valid(&p.memory));
}

static void prior_recall_test(Leo *leo) {
    NeoParliament p = {.gain=NEO_GAIN, .mask=15, .field_opening=1, .recall_prior=1};
    assert(!p.memory.episode_count && !p.prior_id);
    neo_hear_line(&p, leo, "Copper copper.");
    neo_hear_line(&p, leo, "Copper?");
    assert(!p.prior_id); /* Two mentions in one older episode count once. */
    neo_hear_line(&p, leo, "The hinge is shut.");
    neo_hear_line(&p, leo, "COPPER has cooled.");
    assert(p.prior_id == 2);
    neo_hear_line(&p, leo, "The hinge swings.");
    neo_hear_line(&p, leo, "I can see the HinGe again.");
    assert(p.prior_id == 5);
    neo_hear_line(&p, leo, "Copper, copper!");
    assert(p.prior_id == 4);
    neo_hear_line(&p, leo, "The copperplate is here again.");
    assert(!p.prior_id); /* Whole-word match, and Leo's existing stop words. */

    for (int i = 0; i < NEO_EPISODES; i++) neo_hear_line(&p, leo, "...");
    neo_hear_line(&p, leo, "Copper.");
    assert(!p.prior_id);
    neo_hear_line(&p, leo, "Copper.");
    uint64_t previous = p.memory.human_turns;
    neo_hear_line(&p, leo, "Copper.");
    assert(p.prior_id == previous);

    const uint16_t split[] = {' ', 'L', 'e', 'o', '\'', 's', '-', 'b', 'e', 'l', 'l', ' '};
    neo_owner = &p;
    for (int n = 0; n < (int)(sizeof split / sizeof *split); n++) {
        neo_prepare(leo, leo->presence, split, n);
        assert(p.opening && !p.active && neo_score(leo, 'L', NULL, 3.0f) == 0.0f);
    }
    neo_prepare(leo, leo->presence, split, (int)(sizeof split / sizeof *split));
    assert(!p.opening);
    neo_prepare(leo, leo->presence, NULL, 0);
    assert(p.opening); /* A new sentence, including a repair, has a fresh opening. */
    neo_owner = NULL;

    NeoEpisode suffix = {.count=9, .truncated=1, .token={'c','o','p','p','e','r',' ','o','k'}};
    char surface[NEO_SURFACE_BYTES];
    neo_episode_surface(leo, &suffix, surface);
    assert(!strcmp(surface, "       ok"));
}

static void consolidation_test(const char *corpus) {
    NeoParliament p = {0};
    Leo *leo = neo_birth(corpus, &p);
    assert(leo);
    leo->inner_ticks = NEO_REPLAY_INTERVAL - 1;
    assert(neo_inner_tick(leo, &p, 1) < 0); /* No human history at birth. */
    neo_hear_line(&p, leo, "The bell is quiet.");
    neo_hear_line(&p, leo, "The room is warm.");
    NeoParliament unrehearsed = p;
    NeoMemory before = p.memory;
    uint64_t rng = leo->rng;
    memcpy(leo->presence, p.memory.episode[1].key, sizeof leo->presence);
    memcpy(leo->retention, leo->presence, sizeof leo->retention);
    for (unsigned t = 1; t < NEO_REPLAY_INTERVAL; t++) assert(neo_inner_tick(leo, &p, 1) < 0);
    assert(!memcmp(&p.memory, &before, sizeof before));
    assert(neo_inner_tick(leo, &p, 1) == 1);
    assert(leo->rng == rng);
    for (int e = 0; e < NEO_READERS; e++) {
        NeoExpert *reader = &p.memory.expert[e];
        assert(memcmp(reader->association, before.expert[e].association, sizeof reader->association));
        memcpy(before.expert[e].association, reader->association, sizeof reader->association);
    }
    /* Rehearsal changes only acquired associations, including at higher idle ages. */
    assert(!memcmp(&p.memory, &before, sizeof before));
    for (int i = 0; i < NEO_EPISODES; i++) {
        neo_hear_line(&p, leo, "I am here.");
        neo_hear_line(&unrehearsed, leo, "I am here.");
    }
    assert(!memcmp(p.memory.episode, unrehearsed.memory.episode, sizeof p.memory.episode));
    for (unsigned i = 0; i < NEO_EPISODES; i++) assert(p.memory.episode[i].id > 2);
    for (int e = 0; e < NEO_READERS; e++) {
        const NeoExpert *reader = &p.memory.expert[e];
        assert(memcmp(reader->association, unrehearsed.memory.expert[e].association, sizeof reader->association));
    }
    finish(leo);
}

static void school_across_sleep(const char *corpus, const char *path) {
    NeoParliament live = {.gain=NEO_GAIN, .mask=15, .field_opening=1, .recall_prior=1};
    NeoParliament resumed = live;
    Leo *a = neo_birth(corpus, &live), *b = neo_birth(corpus, &resumed);
    assert(a && b);
    char answer[LEO_LINE_BYTES];
    neo_owner = &live;
    neo_hear_line(&live, a, "Velun.");
    leo_respond(a, "Velun.", answer, sizeof answer);
    assert(!strcmp(answer, "Velun?"));
    assert(neo_save(a, &live, path) && neo_load(b, &resumed, path));
    for (int i = 0; i < 128; i++) neo_inner_tick(b, &resumed, 1);
    assert(!strcmp(b->school.pending, "velun") && leo_school_glyph(b, "velun") < 0);
    neo_owner = &resumed;
    neo_hear_line(&resumed, b, "Light.");
    leo_respond(b, "Light.", answer, sizeof answer);
    assert(!b->school.pending[0] && leo_school_glyph(b, "velun") == leo_glyph_seed("light"));
    finish(a);
    finish(b);
    unlink(path);
    neo_owner = NULL;
}

static void full_bank_resume(const char *corpus, const char *path) {
    NeoParliament live = {.gain=NEO_GAIN, .mask=15, .field_opening=1, .recall_prior=1};
    NeoParliament copy = live;
    Leo *a = neo_birth(corpus, &live), *b = neo_birth(corpus, &copy);
    assert(a && b);
    neo_owner = &live;
    for (int turn = 0; turn < 105; turn++) {
        char reply[LEO_LINE_BYTES];
        const char *line = turn % 2 ? "The bell is quiet." : "The room is warm.";
        neo_hear_line(&live, a, line);
        leo_respond(a, line, reply, sizeof reply);
    }
    assert(a->n_moment == LEO_MOMENTS && a->moment_cursor > 0);
    assert(neo_save(a, &live, path) && neo_load(b, &copy, path));
    assert(!memcmp(a->moment, b->moment, sizeof a->moment));
    assert(a->moment[0].kind == 3);
    unlink(path);
    /* Old expert snapshots can already have spent their origin slot. */
    a->moment[0] = a->moment[1];
    assert(neo_save(a, &live, path));
    finish(b);
    b = neo_birth(corpus, &copy);
    assert(b && neo_load(b, &copy, path));
    assert(!memcmp(a->moment, b->moment, sizeof a->moment));
    for (int tick = 0; tick < 128; tick++) {
        leo_inner_tick(a);
        leo_inner_tick(b);
    }
    assert(!memcmp(a->presence, b->presence, sizeof a->presence));
    assert(!memcmp(a->retention, b->retention, sizeof a->retention));
    assert(a->rng == b->rng && a->inner_ticks == b->inner_ticks);
    finish(a);
    finish(b);
    unlink(path);
    neo_owner = NULL;
}

int main(void) {
    assembly_test();
    directional_learning();
    independent_votes();
    char directory[] = "/tmp/neoleo-test.XXXXXX";
    assert(mkdtemp(directory));
    char corpus[1200], saved[1200], damaged[1200];
    snprintf(corpus, sizeof corpus, "%s/corpus.txt", directory);
    snprintf(saved, sizeof saved, "%s/snapshot.neostate", directory);
    snprintf(damaged, sizeof damaged, "%s/damaged.neostate", directory);
    FILE *f = fopen(corpus, "w"); assert(f);
    for(int i=0;i<8;i++) fputs(
      "Leo likes the quiet room. Leo hears the small bell. The bell is quiet. "
      "The room is warm. I am here with Leo. I hear the bell. The bell is loud. "
      "Leo likes the light. The light is warm. I am listening to you.\n", f);
    assert(!fclose(f));
    full_bank_resume(corpus, saved);
    consolidation_test(corpus);
    school_across_sleep(corpus, saved);
    NeoParliament control={.gain=NEO_GAIN,.mask=15}, off={.gain=0,.mask=15};
    Leo *a=neo_birth(corpus,&control), *b=neo_birth(corpus,&off);
    assert(a&&b);
    bank_test(a);
    prior_recall_test(a);
    assert(neo_memory_valid(&control.memory));
    assert(!memcmp(&control.memory,&off.memory,sizeof control.memory));
    assert(control.memory.expert[0].observations > 0);
    assert(memcmp(control.memory.expert[0].association,
                  control.memory.expert[3].association,
                  sizeof control.memory.expert[0].association));
    const char *lines[]={"I am here with Leo.", "The bell is quiet.",
                         "The bell is loud.", "I am listening to you."};
    for(int i=0;i<4;i++) {
        char left[LEO_LINE_BYTES],right[LEO_LINE_BYTES];
        neo_hear_line(&control,a,lines[i]);
        neo_hear_line(&off,b,lines[i]);
        NeoMemory before=off.memory;
        neo_owner=NULL; leo_respond(a,lines[i],left,sizeof left);
        neo_owner=&off; leo_respond(b,lines[i],right,sizeof right);
        assert(!strcmp(left,right));
        assert(a->rng==b->rng && a->turns==b->turns);
        assert(!memcmp(&before,&off.memory,sizeof before));
        assert(!memcmp(a->presence,b->presence,sizeof a->presence));
    }
    assert(off.choices > 0 && off.changed_top == 0);
    assert(!memcmp(&control.memory,&off.memory,sizeof control.memory));
    /* Online learning changes a later decision surface, without learning
     * from the expert's own generated continuation. */
    NeoMemory before=off.memory;
    neo_hear_line(&off,b,"The bell is loud.");
    assert(memcmp(&before,&off.memory,sizeof before));
    off.gain=NEO_GAIN;
    neo_owner=&off;
    before=off.memory;
    char response[LEO_LINE_BYTES];
    leo_respond(b,"The bell is loud.",response,sizeof response);
    assert(!memcmp(&before,&off.memory,sizeof before));
    assert(neo_save(b,&off,saved));
    assert(!neo_save(b,&off,saved)); /* existing snapshot is preserved */
    NeoParliament resumed={.gain=NEO_GAIN,.mask=15};
    Leo *c=neo_birth(corpus,&resumed); assert(c);
    assert(neo_load(c,&resumed,saved));
    assert(!memcmp(&off.memory,&resumed.memory,sizeof off.memory));
    assert(b->rng==c->rng && b->turns==c->turns);
    for(int i=0;i<2;i++) {
        char original[LEO_LINE_BYTES],continued[LEO_LINE_BYTES];
        neo_hear_line(&off,b,lines[i]); neo_hear_line(&resumed,c,lines[i]);
        neo_owner=&off; leo_respond(b,lines[i],original,sizeof original);
        neo_owner=&resumed; leo_respond(c,lines[i],continued,sizeof continued);
        assert(!strcmp(original,continued) && b->rng==c->rng);
        assert(!memcmp(&off.memory,&resumed.memory,sizeof off.memory));
    }
    /* A different corpus and a damaged body must reject the snapshot. */
    uint64_t hash=c->model.corpus_hash;
    c->model.corpus_hash^=1;
    assert(!neo_load(c,&resumed,saved));
    c->model.corpus_hash=hash;
    FILE *src=fopen(saved,"rb"),*dst=fopen(damaged,"wb");assert(src&&dst);
    int byte; long count=0;
    while((byte=fgetc(src))!=EOF) {if(count++==100)byte^=1;fputc(byte,dst);}
    fclose(src);fclose(dst);
    before=resumed.memory;
    assert(!neo_load(c,&resumed,damaged));
    assert(!memcmp(&before,&resumed.memory,sizeof before));
    dst=fopen(damaged,"wb");assert(dst);fputs("NEOLEO01",dst);fclose(dst);
    assert(!neo_load(c,&resumed,damaged));
    neo_owner=NULL;
    finish(a);finish(b);finish(c);
    unlink(corpus);unlink(saved);unlink(damaged);rmdir(directory);
    puts("Neo Leo: causal learning, four votes, disabled parity, source isolation, "
         "online updates, exact resume, exclusive save and corruption gates passed.");
    return 0;
}

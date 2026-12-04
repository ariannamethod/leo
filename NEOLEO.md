# Neo Leo — experts in the metaweight field

Neo Leo is an experimental voice of the existing Leo body. Four readers of
its corpus-grown meaning field vote on the next token. Their experience is
directional co-occurrence learned from `leo.txt` and subsequently heard human
text. Oleg proposed this connection between PostGPT's metaweights, Q's
parliament and NoTorch's continuing experts during the November 14 conversation.

The first experiment lives in `neoleo.c`. It includes the current native body
and supplies three optional selection hooks. The ordinary `leo` executable
does not enable them. The first-token doors, lived-word support, recurrent
body, origin, School and sentence-phonon process continue to belong to Leo.

## Run

```sh
make neoleo
./neoleo --seed 20261114 --save first.neostate
# Type one message per line. End input with Ctrl-D to save.
./neoleo --load first.neostate --save second.neostate
```

Every snapshot destination must be new. A single `.neostate` contains the body,
its RNG and heard history, the four continuing experts, their traces and the episode bank. Checksums
and the corpus identity are checked before resuming. Publication uses an
exclusive new-path link after writing and syncing a private staged file.
Snapshots use the host's native numeric layout, like the existing Leo body.
The standalone experiment does not attach to the running `leo --serve` body.

```sh
./neoleo --load first.neostate --off
./neoleo --load first.neostate --mask 14 --trace without-first.jsonl
```

`--off` sets the voting gain to zero; the experts still hear and accumulate
experience. `--mask` selects the four voting seats as bits 0–3, with `15` as the
default. A mask does not erase or stop learning in the muted seat. Gain and mask
are run options, so repeat an ablation option when resuming that ablation.
An explicit `--seed` overrides the restored RNG; omit it for exact continuation.
`--trace` also requires a new path. It records each sampling decision's legal
candidate count, leading token before and after voting, selected token, votes, source episode IDs and gates. Leo's SPA can later reject an internally sampled repair;
the trace includes those internal choices, not only visible output tokens.

## The four continuing readers

All coordinates come from Leo's 48-dimensional co-occurrence field. Each
reader has a 48-by-48 directional association table and a 48-dimensional
heard trace. Their context decays are `0`, `0.5`, `0.85` and `0.97`.
These time scales give four different views of the same text without assigning
handwritten personalities or canned responses.

For each observed token, a reader first predicts from the preceding context.
Its quality tracks cosine agreement with the newly observed token. The
association table then accumulates the outer product of that token's meaning
and the normalized preceding context. The running-average rate becomes
`1/4096` after 4,096 observations, leaving room for later contact to matter.
The context resets at each human message; the separate heard trace continues
between messages. Bootstrap does not populate the human heard trace.

For a speech decision, each reader forms a normalized query from `0.55`
intention, `0.25` heard trace and `0.20` current sentence context. Multiplying
by its association table yields its predicted direction. Each legal candidate
receives a cosine vote in the same corpus coordinates. Gates are the softmax
of twice the readers' accumulated quality; a muted seat has gate zero.
The combined vote, scaled by `0.75`, enters the existing score **before** the
top-48 selection and sampling.

Learning occurs on the corpus and human text. Own generated tokens contribute
to the current sentence context, while the association tables and heard bank
remain unchanged during generation, including speculative SPA repairs.
The first version has four fixed seats. Birth/death, learned write gating,
cross-corpus transport and a daemon are subsequent experiments.

## First measurements — 2026-11-14

`make test-neoleo` checks causal directional learning, independently effective
votes, disabled parity against the same body with no owner, isolation of
heard memory from generation, online updates, exact resumed answers and RNG,
new-path snapshot protection, wrong-corpus refusal and damaged-state refusal.
The existing `./court --self-check leo.txt` passes. GCC's generated assembly
for ordinary Leo is identical to main `b842f6f` after excluding the source
filename directive. GCC retains the existing body's qualifier and `strncpy`
warnings; this experiment adds no new compiler warnings.

AddressSanitizer and UndefinedBehaviorSanitizer pass the same test. LeakSanitizer
cannot run in this traced executor; that run was repeated with leak detection
disabled and address/undefined checks active.

The fixed comparison is reproducible with:

```sh
python3 experiments/neoleo_compare.py /tmp/neoleo-comparison-new
```

It keeps every answer for eight successive messages, seeds `20261114`, `203`
and `42`, and three arms: all experts, zero voting gain and first seat muted.
Each arm starts from the same corpus and seed and then continues its own
accepted answers. The raw responses and summaries are retained beside this
document under `experiments/neoleo_001/`.

On the three all-expert trajectories, the leading candidate changes at 2/79,
3/69 and 2/89 internal selections. Disabled votes change it at 0/76, 0/80 and
0/85. All experts versus disabled produce different complete replies on 21 of
24 turns. Muting the first expert changes 2 of 24 replies, both at seed 42.

Reading all 72 answers finds unfinished clauses and topic drift in both main
arms. The `quiet → loud` and `cold → warm` changes are not explicitly retained
in the corresponding replies. At seed 203, the expert arm says
`Leo thought of the hum. He is not sure.` when listening to the bell; at seed
20261114 it instead says `He is a small Leo. He is a little sad.`
The shared School question `Staying?` appears in every arm.

The next experiment should target the link between heard content and the vote:
measure the candidate score attributable to a particular heard episode and
test whether its removal changes that content's continuation. Across the 237 all-expert internal choices, the mean spread between the
four votes on the selected token is 0.003666; the largest is 0.017485.
Context-conditioned association retrieval is the next candidate for increasing
useful differences between their votes.

## 002 — a dynamic parliament

Four continuing readers accumulate directional associations. At each choice,
Leo computes pressure from the COMPLEX chamber (0.45), novelty of the latest
heard episode (0.35), and mean pairwise disagreement between reader
predictions (0.20). Each family gets a budget of `1 + round(3 * pressure)`.
Continuing readers are chosen by quality and prediction diversity. Up to four
further voices come from matching heard episodes.

The bank holds 32 human messages. Each keeps the last 256 BPE tokens and their
frequency-weighted meaning. Within each retrieved episode, preceding context
votes for the meaning of its successor. Gates share one normalization across
both families. Each trace seat has an episode ID, vote, gate and additive
contribution. The turn ID aligns internal choices with their human message.

Use `--fixed` to give each family its full budget, `--no-episodes` to withhold
temporary voices, `--mute-episode N` to withdraw one heard episode from the
assembly, and `--legacy` to replay 001. An episode withdrawal changes the
eligible pool and renormalizes its gates. These options apply per invocation.
The version 2 snapshot stores the bank. Version 1 snapshots load with their
original readers and an empty episode bank.

Reproduce the December recovery with
`python3 experiments/neoleo_replay.py /tmp/neo-002-new`. The script checks
the original 48 legacy/off replies and retains all 168 new answers and their
compressed vote traces. The three seeds share the November corpus and inputs.

The recovery replay reproduced the November counts. Of 24 paired turns,
16 answers differed against the full-budget assembly, 19 against the four
legacy readers, 21 against zero gain, and 19 against dynamic assembly without
episode voices. Four voices participated in 149 choices and six in 97.
Voting changed the leading candidate on seven of these 246 choices. Muting
episode 3 changed one of the three shared-snapshot follow-ups. Muting absent
episode 9999 preserved the complete traces and replies. On seed 42 the bell
enters the correction reply and the follow-up moves to a book. Stable
retention through a later neutral turn is the next question.

## 003 — hearing an update across silence

The Python legacy branch stores episode metrics in `episodes.py` and explores
remembered material in `dream.py`. Native Leo already revisits a moment on an
inner tick, settling his presence, retention and chambers. The expert CLI now
exposes that native operation with `--idle-before N` (0–4096). Ticks run once
after birth or restoration, before any new human line. Zero is the default.
A CLI test checks the persisted clock, a changed body, an identical expert
bank and RNG, and exact continuation after saving the rested body.

Run `python3 experiments/neoleo_silence.py /tmp/neo-silence-new` after
`make neoleo`. Each of two scenes runs at three seeds. Leo hears a change
(quiet to loud, or cold to warm), then the same intervening human line.
From each resulting snapshot he receives a subject cue after 0 or 128 ticks,
with the correction episode eligible or muted. All 24 probe replies, 24
warmup replies and decision traces are in `experiments/neoleo_003/`.

In the eligible zero-tick arms the cue itself (episode 5) and the intervening
line (episode 4) each voted in all 64 internal decisions. The correction
(episode 3) voted once, on the bell scene at seed 42. Withdrawal changed
0/6 replies at either interval. Silence moved the combined expert score on
all 64 matched selected tokens (maximum absolute difference 0.000219), and
all six accepted replies remained identical. No eligible probe reply named
the tested subject or its updated adjective. The narrowest next target is
retrieval of a *prior* subject-bearing episode when the topic returns.

## 004 — a prior episode after the field opens

In the default `neoleo` run, Leo's native selector chooses the entire first
word of each sentence-phonon. A word can span several BPE tokens. The
experts wait for a boundary after its letters, including across apostrophes
and hyphens. A fresh phonon or repair starts with an empty token history.
Hearing still moves the body, intention and attention before speech.

Once per human turn, the assembly compares whole words in the newly heard
episode with the older entries in its 32-episode bank. A cue needs at least
three letters and two distinct older episodes. Matching uses Leo's ASCII
word boundaries and School stop words. Of the recurring cues, it takes the
one with the smallest product of its episode count and one plus its birth
corpus frequency. A tie goes to the most recent matching episode. A retained
suffix begins at its first known word boundary. The selected episode is the
last time Leo heard the cue before this turn.

After the opening, that episode gets one of the assembly's existing seats.
Its vote is a projection of its own lived token transitions onto each
candidate's semantic vector. The ordinary chamber-dependent admission
threshold sets the minimum gate. The rest of the assembly uses its usual
budget. The trace's `prior_id` records the match even when its seat is muted.
Seat IDs, gates and contributions show what actually voted.

The Python lineage selects the first seed from the field. PostGPT grows
bigram, trigram and Hebbian metaweights from its text. Q updates a parliament
through NoTorch and writes a spore carrying chamber state, prophecies and
periodic elements. The older C Leo's GGUF spore carries his own grown
embeddings, voices and retention. Here the new connection uses the episode
bank already present in a native v2 `.neostate`. At birth that bank is empty.
After restoration the same corpus and the saved hearing supply the evidence
for recall. The route itself is recomputed on the next human turn.
[Python Leo](https://github.com/ariannamethod/leo/blob/46d2395aa0bb17a8e928a047eca3e9a1f8329700/leo.py#L3177-L3196) ·
[C Leo's spore](https://github.com/ariannamethod/leo/blob/50a46e1cadac2f846c6a8d78a8177924ada7a1f2/leo.c#L4538-L4560) ·
[PostGPT](https://github.com/ariannamethod/postgpt/blob/b711595defb135231dda9858677a4a66578d0d9b/postgpt.c#L241-L404) ·
[Q's parliament](https://github.com/ariannamethod/q/blob/aa4f39ce9ae796d85d6ff109a6c50ed794547fc6/postgpt_q.c#L971-L1016) ·
[Q's spore](https://github.com/ariannamethod/q/blob/aa4f39ce9ae796d85d6ff109a6c50ed794547fc6/postgpt_q.c#L1905-L1931)

Reproduce with `make neoleo` and
`python3 experiments/neoleo_prior.py /tmp/neo-prior-new` on the archive's
native numeric layout. The replay reconstructs all six 003 snapshots and
checks their SHA-256 hashes before branching. Every arm hears the same probe
at zero additional ticks. `--field-opening` keeps the new opening and uses
the 002 episode selector. `--assembly-002` replays the full 002/003 behavior.
`--legacy` continues to select 001.

| Same six saved bodies | Correction votes with nonzero contribution after opening | Replies naming the subject | Replies naming the update |
| --- | ---: | ---: | ---: |
| Field opening, 002 episode selection | 1 / 50 | 1 / 6 | 0 / 6 |
| Field opening, prior episode seat (default) | 50 / 50 | 0 / 6 | 0 / 6 |
| Prior episode muted | 0 / 50 | 1 / 6 | 0 / 6 |
| Zero gain | 0 / 63 | 0 / 6 | 0 / 6 |

All six initial sampled openings matched the corresponding zero-gain runs.
All 12 guarded choices in the default arm had zero expert contribution.
Withdrawing episode 3 changed three accepted replies. In the room scene at
seed 42 the eligible reply was “He said goodnight to the dark. The slow creak
of it.” With the episode muted Leo said “He would miss the small life. The
room is full of leaves.” The correction reached the vote in every eligible
choice. The updated property reached zero of six accepted replies.
[Full replies and traces](experiments/neoleo_004/)

## 005 — what the body rehearses in silence

The old Python README already placed the mother and child in the street.
The child's words reach her. What she says belongs to the person who has
lived that day. Klaus gives this distinction an unusually clear implementation.
At a fresh exhale, soma and a small MetaKlaus term set the opening scores.
With a preceding exhale, his own last words also enter the next one. HAiKU
carries the exchange past the public poem into an inner answer, three rings
of reflection and sometimes a dream. Its recorded 24-turn evening lets us
hear a dream friend's line return when the opening question comes back.
[Python Leo](https://github.com/ariannamethod/leo/blob/46d2395aa0bb17a8e928a047eca3e9a1f8329700/README.md#L95-L117) ·
[Klaus](https://github.com/ariannamethod/klaus.c/blob/6fad88329538f0a820d5266796d456c9133559c6/klaus.c#L2687-L2736) ·
[HAiKU's evening](https://github.com/ariannamethod/haiku.aml/blob/da750619bf781f505c8242928fb4db07b46c0945/examples/evolution.txt)

Neo Leo can now consolidate expert associations during an explicit idle
interval. Every 32nd lifetime tick, after Leo's native inner tick has settled
the body, presence and retention each contribute half of the cosine score
for the entries in the heard episode bank. The strongest positive match
with at least two tokens can replay. Repeated selection is possible. The four
readers revisit its original token order at their existing online learning
rate. Only their association matrices change during this rehearsal. Human
turns, heard traces and the readers' measured prediction quality still count
actual exposure. The existing v2 snapshot carries the resulting matrices.

Use `--idle-before 128` for four replay opportunities. The CLI reports the
selected episode IDs and their replay counts. `--no-consolidation` runs the
same native inner ticks with expert rehearsal disabled. Historical router
flags also select their original body-only idle behavior. The program
advances idle time explicitly. Closing a process and reopening it splits an
interval exactly, including a split between two replay boundaries.

A review on #258 identified a different event at restart. Once all 192
native moment slots filled, the circular writer could evict the permanent
origin, and loading an expert snapshot could then replace a conversational
moment with a freshly created origin. The live writer now skips the origin.
A previously saved expert bank resumes byte for byte, including an old full
ring that has already lost that moment. The regression reproduces the former
mismatch after 105 real turns. [Review](https://github.com/ariannamethod/leo/pull/258#discussion_r4776832457)

Reproduce the crossed histories with `make neoleo` and
`python3 experiments/neoleo_experience.py /tmp/neo-005-new`. Each history
contains both descriptions of the bell or room. Their order changes. The same
neutral human line follows. At three seeds, each of the twelve resulting
bodies receives 128 inner ticks twice, once with consolidation and once with
native settling alone. Both receive each of two present cues with the same
probe RNG. The two probes differ by a single noun. The archive includes
warmups, all 48 replies, snapshot hashes, replay counts and vote traces.

| Matched comparison | Different spoken replies |
| --- | ---: |
| Reverse the history, same on-topic cue and RNG | 3 / 6 |
| Reverse the history, same other-topic cue and RNG | 3 / 6 |
| Change just the noun in the cue, same history and RNG | 10 / 12 |
| Enable expert rehearsal, same history, cue, native body and RNG | 0 / 24 |

The first three counts matched across the two idle modes. At the first eligible
decision in each of the 24 rehearsal pairs, the selected token matched and its
combined expert score differed. Each pair also had the same sampled opening
prefix. In all twelve pre-probe comparisons the native body hashes matched and
the expert memory hashes differed. A separate test retains the association
difference even after 32 further human turns have evicted the rehearsed episodes.

In every bell history, all four replays selected the quiet bell. In every room
history, all four selected the cold room. This held in both temporal orders.
On-topic, the newest adjective occurred in 1/12 replies and the previous
adjective in 0/12, in each idle mode. The single match described a quiet joy.
At seed 203 Leo answered the same bell cue with “The air is electric. He was a
little sad.” when loud came last, and “The world is a quiet joy. That is a kind
of dark.” when quiet came last.

School has its own test across this boundary. On a small corpus, “Velun.”
elicits “Velun?” before saving. The question stays open through restoration
and 128 inner ticks. Hearing “Light.” then binds the new word to the light glyph.
[Full replies and votes](experiments/neoleo_005/)

## 006 — four visits with the same Leo

Astra spoke with one Neo Leo over 22 turns. Follow-ups came from the preceding
reply. At turns 5, 10, 16 and 22 the session closed and saved its state. Only
birth supplied an explicit seed. Before the three returns, Leo spent 96, 128
and 160 inner ticks respectively. His first heard line about the stone
replayed three times before visit two. Episode 7, Astra's question about a
small lie on the sill, replayed four times before visit three and five before
visit four.

School held its question about `veylin` through the second restart. Astra's
definition mentioned both light and the stone casting it on the wall. The
binding in the third and fourth snapshots is `veylin → stone`. In this answer
`light` occurs twice and `stone` and `wall` both count toward the stone glyph.
School resolves tied counts in glyph table order. The separate exchange
“Ship?” followed by “A boat. A ship carries people over water.” left
`ship → water` in the same snapshots.

The withdrawal test included every spoken turn on which the prior-episode
selector matched an earlier visit and that specific episode contributed a
nonzero vote. Six qualified. Each probe restored the precise pre-turn body
and RNG. The intact reply and its entire choice trace matched the live visit
apart from the per-process choice number. Withdrawing the selected episode
changed one reply. At turn 19 the wheel question from turn 14 contributed
at 12 internal choices. With it, the second sentence was “He is a smell that
cannot be held.” With it muted, the second sentence was “He is a good day.”
These controls ran on separate copies after the visits.

`./neoleo inspect SNAPSHOT [--corpus FILE]` reads a native snapshot through
the ordinary checked loader. The JSON gives the body and hearing clocks,
moment count, retained episode IDs in chronological order, fingerprints of
the four readers' association matrices, the open School question and its
learned bindings. A fingerprint identifies a matrix on the snapshot's native
numeric layout. The visit record uses SHA-256 for whole-file identity.

Rebuild the four checkpoints with
`python3 experiments/neoleo_visits.py /tmp/neo-visits-new` after
`make neoleo`. The fourth checkpoint is also available as a compressed
`.neostate` for a new conversation on a compatible host.
[Read the visits or resume this Leo](experiments/neoleo_006/)

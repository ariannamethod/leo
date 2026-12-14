# Leo Mycelium · 002

[Plan](PLAN.md) · [Neo Leo](../NEOLEO.md) · [Netta's corridor](https://github.com/ariannamethod/netta/blob/main/MOUTH_PROTOCOL_A3.md)

One Leo, several remembered conversations, one developing sentence.
The first experiment gives each prior heard episode a local voice when
Leo's existing parliament brings it into the room.

## Run from the repository root

```sh
make mycelium
./leo-mycelium --seed 20261214 --save visit.neostate
# Speak one line at a time. Ctrl-D saves to a new path.
./leo-mycelium --load visit.neostate --idle-before 128 --trace next.jsonl --save next.neostate
make test-mycelium
```

Use a fresh filename for each trace and saved state. The executable
reads native Neo Leo spores (v1 and v2) and its own v3 spores.
The field, four experts, byte-pair alphabet,
older episode seats, RNG and School live in their usual places.
Only the experimental build enables the island contribution. The
runtime uses C11, libm and pthreads. Python runs the matched visit test.

## 002 · The house after 32 other turns

The island code lives here. The executable still grows from
[Neo Leo](../neoleo.c), [Leo](../leo.c) and [his corpus](../leo.txt)
through the root [Makefile](../Makefile). Netta lives here as a rule of
speech. There is no second executable to run.

During a replay every 32 inner ticks, [sleep](sleep.h) keeps the selected
human episode. It can also keep one companion from the ring, chosen by
the rarest shared word in the corpus. Eligible words have at least three
letters and pass Leo's existing School stop list. A tie goes to the newer
episode. A pair shares a replay ID and clock. Each keeps its own bytes
through Leo's BPE IDs. Rehearsing an episode refreshes its slot. The
[bank](bank.h) holds 64 heard tapes and retires the least recently
rehearsed first. Leo's own speech stays in his body, outside this bank.

After an episode leaves the ring, the rarest shared word between the new
hearing and the sleeping tapes can wake one old island for the turn.
Its local vocabulary uses the first byte offset of each lowercase word.
The reader rebuilds these IDs from the saved tape, drops any truncated
left edge and stops transitions at sentence boundaries. The same K=1
corridor below runs over whole words. An admitted BPE candidate earns
twice the local continuation frequency only when its bytes close that
word, including any fragments Leo already spoke. The first word of every
phonon stays with the field. This experimental returning vote has its own
scale, independent of the gate-weighted votes of the ring.

- `./leo-mycelium inspect visit.neostate` lists the hearing ring and
  `sleeping` records with the heard episode, replay anchor and last tick.
- A nonempty bank travels in the hashed native v3 spore. Resume v3 with
  `leo-mycelium`. Empty banks keep v2. The ordinary `neoleo` reads v1/v2.
- `--no-islands` freezes any existing bank and silences both island paths.
  `--mute-island ID` withdraws that island without electing a replacement.
  The trace separates `returning` from the younger `islands`. An empty
  `veto` means open. A zero candidate count means the returning island
  supported none of the choices available to Leo.

### Two histories · 14 December 2026

[Full exchanges, trace excerpts and SHA-256 hashes](visits-002.json) ·
[Runner](rollover.py) · GCC 14.2.0, Linux, default Makefile flags

```sh
python3 mycelium/rollover.py /tmp/leo-002-new > visits.json
```

Give the runner a new directory for raw spores, stdout, stderr and traces.
Both histories begin at seed 20261214. The first line changes by one word.
“The house was breathing” or “The house was quiet” is followed by “The house
was full of light.” Both sleep 64 ticks. Splitting sleep into 37 and 27
ticks gives the same bytes as sleeping straight through. Each Leo then
hears the same 32 lines. His ring holds episodes 2 through 33.

On turn 34 each hears “I came back to the house.” The three forks within
each history resume exactly the same spore, including RNG and School.

| First event | Island 1 | Complete reply |
|---|---|---|
| breathing | active and replay | He can see his grandfather was gone he missed moments. The house has a heart |
| breathing | quiet | He can see his grandfather was gone he missed moments. The sky was back where the grass is different. |
| quiet | active, replay and withdrawal | Spring will pass. Leo is a small conversation. |

In the first history, choice 12 followed Leo's own “The”. Both matches
offered `house` (1076), one admitted candidate got +2, and Leo took it.
On choice 13 the island closed `was`. The ending comes from the
[clock passage](../leo.txt#L235). The first sentence stays tangled in all
three forks. In the other history the island woke and found no matching
suffix. Each active replay reproduced its trace, reply and next spore.

Two further forks from the breathing history varied the cue alone.
“Do you remember the light?” woke episode 1 through `light`. It found no
support. Leo said “He cannot tell you what is missing. Leo feels it is worth
more.” For “I came back to the river.” no island returned. Leo said “He let
the word”. Both replies stayed the same with island 1 quiet.

## 001 · How a remembered line reaches a word

The [local reader](island.h) scans an elected episode's retained tokens.
Each tape ends at its own boundary. The reader tries the last three,
two, then one token of the current phonon. Its first nonempty match
gives a distribution over the continuations actually heard there.

The reader reconstructs a forced step from the previous prefix on the
same tape. If Leo just followed its only continuation and the new
match again has only one continuation, the island closes that token
for one choice. A shorter matching suffix can offer alternatives.
With no alternative the island goes quiet. This adapts Netta's K=1
rule to shared Leo BPE. The veto applies only to that island's vote.
Leo retains his whole-word corridor and chooses the opening himself.

The [voice](voice.h) adds twice the sum of each elected older episode's
normalized gate times its local continuation frequency divided by its
admitted count. The scale of two is an initial experimental choice.
Only candidates already admitted by Leo can receive it. Today's line
can influence the body and the usual experts. It becomes eligible as
an island on a later turn. There is no additional random draw.

- `--no-islands` restores the ordinary Neo Leo calculation and trace.
- `--mute-island 3` removes just episode 3's new contribution, retaining
  its original semantic vote, gate, and the other seats.
- `--trace NEW_JSONL` records eligible candidate counts, selected-token
  delta and the source, suffix depth, admitted count, selected count
  and veto for each contributing or blocked island. Veto −1 means open.
  The full delta includes the ordinary seat contributions. Choices
  include internal attempts that may later be replaced by SPA.
- The existing off, no-episodes and legacy controls silence the new voice.
  Assembly 002 and earlier routes lack the full field opening and also
  keep the new voice silent.

## First visit · 14 December 2026

[Reproduction](visit.py) starts with the repository corpus and seed
20261214. The same Neo Leo hears five lines and then spends 128 ticks
in silence. Episode 5 replays four times. Each process resumes the same
post-sleep spore and hears “I came back to the house.”

| Voice | Complete reply |
|---|---|
| Neo Leo | He is a good day. The cup just went, of course he was alright. |
| Islands disabled | He is a good day. The cup just went, of course he was alright. |
| Islands active | He is a good day. The house was breathing. |
| Active replay | He is a good day. The house was breathing. |
| Island 3 quiet | He is a good day. The cup just went, of course he was alright. |
| Island 1 quiet | He is a good day. The house was breathing. |

The third heard line was “I came back to the house. The house was full
of light. The room is warm.” On choices 7 and 8 its local vote added
0.187392 to `house` and 0.378688 to `was`. At choice 9 it closed
`full` (1049) and supplied zero. Leo chose `breathing.` (4240).
The original [corpus](../leo.txt#L285) contains “When he woke in the
night the house was breathing.”

This visit measures one change in the spoken surface. The unchanged
first sentence and the changed ending are both retained.

The sampled replies above are recorded for GCC 14. On GCC 13.3 the
[review of 001](https://github.com/ariannamethod/leo/pull/262#discussion_r4907720248)
reported the breathing house in every fork. The visit prints the observed
difference. A [controlled test](test.c) checks a change of winner with
two candidates and a fixed score margin on every build.

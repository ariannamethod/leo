# Leo Mycelium · 001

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
uses native Neo Leo spores. The field, four experts, byte-pair alphabet,
older episode seats, RNG and School live in their usual places.
Only the experimental build enables the island contribution. The
runtime uses C11, libm and pthreads. Python runs the matched visit test.

## How a remembered line reaches a word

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
first sentence and the changed ending are both retained. The next
comparison should vary the remembered event independently of the cue
and follow the islands across a full bank rollover.

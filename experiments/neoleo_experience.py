"""Cross reversed histories with two present cues at a common sampling seed."""
import argparse
import gzip
import hashlib
import json
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor
from itertools import takewhile
from pathlib import Path
from struct import Struct
from tempfile import TemporaryDirectory

from neoleo_compare import SEEDS

SCENES = {"bell": ("quiet", "loud"), "room": ("cold", "warm")}
FOOTER = Struct("@8s4I3Q")


def run(binary, corpus, lines, *args):
    result = subprocess.run([binary, "--corpus", corpus, *args], text=True, check=True,
                            input="".join(line + "\n" for line in lines), capture_output=True)
    replies = result.stdout.splitlines()
    assert len(replies) == len(lines)
    replays = {int(i): int(n) for i, n in re.findall(r"consolidated episode=(\d+) replays=(\d+)", result.stderr)}
    return replies, replays


def hashes(path):
    data = path.read_bytes()
    magic, version, _, _, memory_bytes, body_bytes, _, _ = FOOTER.unpack(data[-FOOTER.size:])
    assert magic == b"NEOLEO02" and version == 2 and len(data) == body_bytes + memory_bytes + FOOTER.size
    return {k: hashlib.sha256(v).hexdigest() for k, v in
            [("body", data[:body_bytes]), ("expert_memory", data[body_bytes:-FOOTER.size])]}


def trial(binary, corpus, scene, order, seed):
    first, last = SCENES[scene][::order]
    lines = ["I am here with you.", f"The {scene} is {first}.", f"The {scene} is {last}.", "I am here again."]
    probes = {}
    traces = []
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        prior = root / "prior"
        warmup, _ = run(binary, corpus, lines, "--seed", str(seed), "--save", prior)
        for mode, flags in [("body_only", ["--no-consolidation"]), ("consolidated", [])]:
            rested = root / mode
            _, replays = run(binary, corpus, [], "--load", prior, "--idle-before", "128",
                             "--save", rested, *flags)
            results = {}
            for cue in SCENES:
                prompt = f"I came back to the {cue}."
                trace = root / (mode + cue)
                # Earlier replies can consume different numbers of draws. Reset only
                # the probe RNG, after both the history and the idle interval.
                (reply,), _ = run(binary, corpus, [prompt], "--load", rested, "--seed", str(seed), "--trace", trace)
                events = [json.loads(line) for line in trace.read_text().splitlines()]
                assert events and events[0]["opening"] and all(e["turn"] == 5 for e in events)
                assert all(e["prior_id"] == (3 if cue == scene else 0) for e in events)
                for e in events:
                    assert not e["opening"] or (e["delta"] == 0 and e["active"] == 0)
                    traces.append(dict(scene=scene, latest=last, seed=seed, mode=mode, cue=cue, **e))
                words = re.findall(r"[a-z]+", reply.lower())
                first_vote = next(({"id": e["selected"], "delta": e["delta"]} for e in events if not e["opening"]), None)
                prefix = [e["selected"] for e in takewhile(lambda e: e["opening"], events)]
                results[cue] = dict(input=prompt, reply=reply, opening=words[:1], opening_ids=prefix, first_vote=first_vote,
                                    subject_named=scene in words, updated_named=last in words,
                                    previous_named=first in words, choices=len(events))
            probes[mode] = dict(hashes=hashes(rested), replays=replays, cues=results)
        a, b = probes.values()
        assert not a["replays"] and sum(b["replays"].values()) == 4
        assert a["hashes"]["body"] == b["hashes"]["body"]
        assert a["hashes"]["expert_memory"] != b["hashes"]["expert_memory"]
        for cue in SCENES:
            assert a["cues"][cue]["opening_ids"] == b["cues"][cue]["opening_ids"]
        return dict(scene=scene, seed=seed, latest=last, inputs=lines, warmup=warmup,
                    before_idle=hashes(prior), arms=probes), traces


def summarize(rows):
    counts = {}
    for mode in ("body_only", "consolidated"):
        def reply(r, cue):
            return r["arms"][mode]["cues"][cue]["reply"]
        pairs = [tuple(r for r in rows if (r["scene"], r["seed"]) == (scene, seed))
                 for scene in SCENES for seed in SEEDS]
        changed_history = {"on_topic": 0, "other_topic": 0}
        for a, b in pairs:
            for cue in SCENES:
                key = "on_topic" if cue == a["scene"] else "other_topic"
                changed_history[key] += reply(a, cue) != reply(b, cue)
        counts[mode] = dict(history_changes=changed_history, history_pairs_per_cue=len(pairs),
                            cue_changes=sum(reply(r,"bell") != reply(r,"room") for r in rows), cue_pairs=len(rows))
        for field in ("subject_named", "updated_named", "previous_named"):
            counts[mode][field + "_on_topic"] = sum(r["arms"][mode]["cues"][r["scene"]][field] for r in rows)
    comparisons = [(r, cue) for r in rows for cue in SCENES]
    changed = same_tokens = changed_delta = 0
    for row, cue in comparisons:
        control = row["arms"]["body_only"]["cues"][cue]
        replay = row["arms"]["consolidated"]["cues"][cue]
        changed += control["reply"] != replay["reply"]
        x, y = control["first_vote"], replay["first_vote"]
        if x and y and x["id"] == y["id"]:
            same_tokens += 1
            changed_delta += x["delta"] != y["delta"]
    counts["replay"] = dict(changed_replies=changed, pairs=len(comparisons),
                            first_eligible_same_token=same_tokens, first_eligible_changed_delta=changed_delta)
    return counts


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.add_argument("--binary", type=Path, default=Path("neoleo"))
    p.add_argument("--corpus", type=Path, default=Path("leo.txt"))
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    with ThreadPoolExecutor(max_workers=3) as pool:
        jobs = [pool.submit(trial, args.binary.resolve(), args.corpus.resolve(), scene, order, seed)
                for scene in SCENES for seed in SEEDS for order in (1,-1)]
        measurements = [j.result() for j in jobs]
    rows = [r for r, _ in measurements]
    events = b"".join((json.dumps(e, separators=(",", ":")) + "\n").encode()
                      for _, trace in measurements for e in trace)
    (args.output / "choices.jsonl.gz").write_bytes(gzip.compress(events, mtime=0))
    totals = summarize(rows)
    for name, value in [("answers", rows), ("summary", totals)]:
        (args.output / (name + ".json")).write_text(json.dumps(value, indent=2) + "\n")
    print(totals)


if __name__ == "__main__":
    main()

"""Retain matched free-running dialogues and single-snapshot episode interventions."""
import argparse
import gzip
import json
from collections import Counter
from pathlib import Path
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

from neoleo_compare import LINES, SEEDS

ARMS = {"dynamic": [], "fixed": ["--fixed"], "legacy": ["--legacy"],
        "off": ["--off"], "no_episodes": ["--no-episodes"]}


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n")


def replay(binary, corpus, output, seed, control):
    def run(label, lines, *flags):
        trace = output / f"{seed}-{label}.jsonl"
        routing = [] if "--legacy" in flags else ["--assembly-002"]
        cmd = [binary, "--corpus", corpus, "--trace", trace, *routing, *flags]
        result = subprocess.run(cmd, input="\n".join(lines) + "\n", text=True,
                                check=True, capture_output=True)
        answers = result.stdout.splitlines()
        assert len(answers) == len(lines)
        records = [json.loads(line) for line in trace.read_text().splitlines()]
        for record in records:
            seats = record["seats"]
            assert sum(s["gate"] > 0 for s in seats) == record["active"]
            assert abs(sum(s["contribution"] for s in seats) - record["delta"]) < 1e-6
            if "--off" in flags:
                assert record["delta"] == 0 and record["base_top"] == record["voted_top"]
            if "--mute-episode" in flags:
                muted = int(flags[flags.index("--mute-episode")+1])
                assert all(s["episode"] != muted for s in seats if s["gate"])
        trace.with_suffix(".jsonl.gz").write_bytes(gzip.compress(trace.read_bytes(), mtime=0))
        trace.unlink()
        return dict(label=label, inputs=lines, answers=answers), records

    dialogues = {}
    counts = Counter()
    leaders = 0
    for arm, flags in ARMS.items():
        dialogues[arm], records = run(arm, LINES, "--seed", str(seed), *flags)
        if arm in ("legacy", "off"):
            old_arm = "on" if arm == "legacy" else "off"
            old = next(r for r in control if r["arm"] == old_arm and r["seed"] == seed)
            assert dialogues[arm]["answers"] == old["answers"]
        if arm == "dynamic":
            counts.update(r["active"] for r in records)
            leaders = sum(r["base_top"] != r["voted_top"] for r in records)
    branches = {}
    with tempfile.TemporaryDirectory() as tmp:
        for prefix in (2, 3):
            snapshot = Path(tmp)/f"body-{prefix}"
            branches[f"warmup_{prefix}"], _ = run(f"warmup-{prefix}", LINES[:prefix],
                                                "--seed", str(seed), "--save", snapshot)
            if prefix == 2:
                for word in ("quiet", "loud"):
                    for arm in ("dynamic", "off"):
                        name = f"{word}-{arm}"
                        branches[name], _ = run(name, [f"The bell is {word} now.", LINES[3]],
                                                "--load", snapshot, *ARMS[arm])
            else:
                intact = None
                for name, flags in (("all", []), ("mute3", ["--mute-episode", "3"]),
                                    ("absent", ["--mute-episode", "9999"])):
                    branches[name], records = run(name, [LINES[3]], "--load", snapshot, *flags)
                    if name == "all":
                        intact = records
                    if name == "absent":
                        assert intact == records and branches["all"]["answers"] == branches[name]["answers"]
    return dict(seed=seed, dialogues=dialogues, branches=branches,
                active=dict(counts), changed_top=leaders)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--binary", type=Path, default=Path("neoleo"))
    parser.add_argument("--corpus", type=Path, default=Path("leo.txt"))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    control = json.loads((Path(__file__).parent/"neoleo_001/responses.json").read_text())["runs"]
    with ThreadPoolExecutor(max_workers=3) as pool:
        runs = list(pool.map(lambda seed: replay(args.binary.resolve(), args.corpus.resolve(),
                         args.output, seed, control), SEEDS))
    write_json(args.output/"responses.json", runs)
    comparisons = {arm: sum(a != b for run in runs for a,b in zip(
        run["dialogues"]["dynamic"]["answers"], run["dialogues"][arm]["answers"]))
        for arm in ARMS if arm != "dynamic"}
    active = sum((Counter(r["active"]) for r in runs), Counter())
    changed = sum(r["branches"]["all"]["answers"] != r["branches"]["mute3"]["answers"] for r in runs)
    summary = dict(comparisons=comparisons, active=active, changed_top=sum(r["changed_top"] for r in runs),
                   single_episode_changes=changed, answers=sum(len(arm["answers"]) for run in runs
                     for group in ("branches", "dialogues") for arm in run[group].values()))
    write_json(args.output/"summary.json", summary)
    print(summary)


if __name__ == "__main__":
    main()

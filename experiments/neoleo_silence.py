"""Does the corrected episode vote after an intervening turn and native inner ticks?"""
import argparse
import gzip
import hashlib
import json
import re
import subprocess
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory

from neoleo_compare import SEEDS

# The follow-up names the subject and supplies neither adjective.
SCENES = {"bell": ("quiet", "loud", "I am listening to the bell."),
          "room": ("cold", "warm", "I am back in the room.")}


def trial(binary, corpus, root, scene, seed):
    old, new, probe = SCENES[scene]
    prefix = ["I am here with you.", f"The {scene} is {old}.",
              f"The {scene} is {new} now.", "I am here again."]
    label = f"{scene}-{seed}"
    with TemporaryDirectory() as temp:
        snapshot = Path(temp)/"body"
        def run(lines, *args):
            result = subprocess.run([binary, "--assembly-002", "--corpus", corpus, *args], text=True,
                                    input="\n".join(lines)+"\n", capture_output=True, check=True)
            answers = result.stdout.splitlines()
            assert len(answers) == len(lines)
            return answers

        warmup = run(prefix, "--seed", str(seed), "--save", snapshot)
        identity = hashlib.sha256(snapshot.read_bytes()).hexdigest()
        arms = []
        for ticks in (0, 128):
            for muted in (False, True):
                trace = Path(temp)/f"{ticks}-{int(muted)}.jsonl"
                flags = ["--mute-episode", "3"] if muted else []
                answer, = run([probe], "--load", snapshot, "--idle-before", str(ticks),
                              "--trace", trace, *flags)
                data = trace.read_bytes()
                (root/f"{label}-{ticks}-{int(muted)}.jsonl.gz").write_bytes(gzip.compress(data, mtime=0))
                events = [json.loads(line) for line in data.splitlines()]
                assert all(e["turn"] == 5 for e in events)
                votes = [s for e in events for s in e["seats"] if s["episode"] == 3 and s["gate"] > 0]
                assert not muted or not votes
                words = set(re.findall(r"[a-z]+", answer.lower()))
                arms.append(dict(ticks=ticks, muted=muted, answer=answer, choices=len(events),
                                 episode_choices=len(votes), subject=scene in words,
                                 updated=new in words, previous=old in words))
        assert hashlib.sha256(snapshot.read_bytes()).hexdigest() == identity
    return dict(scene=scene, seed=seed, inputs=prefix, warmup=warmup, probe=probe,
                checksum=identity, arms=arms)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.add_argument("--binary", type=Path, default=Path("neoleo"))
    p.add_argument("--corpus", type=Path, default=Path("leo.txt"))
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    with ThreadPoolExecutor(max_workers=3) as pool:
        jobs = [pool.submit(trial, args.binary.resolve(), args.corpus.resolve(), args.output,
                            scene, seed) for scene in SCENES for seed in SEEDS]
        trials = [job.result() for job in jobs]
    (args.output/"answers.json").write_text(json.dumps(trials, indent=2)+"\n")
    totals = Counter()
    for row in trials:
        a, b, c, d = row["arms"]
        totals["idle_changes_with_episode"] += a["answer"] != c["answer"]
        totals["idle_changes_muted"] += b["answer"] != d["answer"]
        for ticks, live, muted in [(0,a,b), (128,c,d)]:
            totals[f"withdrawal_changes_{ticks}"] += live["answer"] != muted["answer"]
            totals[f"updated_word_{ticks}"] += live["updated"]
            totals[f"subject_word_{ticks}"] += live["subject"]
            totals[f"episode_recruited_{ticks}"] += live["episode_choices"] > 0
            totals[f"episode_choices_{ticks}"] += live["episode_choices"]
            totals[f"choices_{ticks}"] += live["choices"]
    (args.output/"summary.json").write_text(json.dumps(totals, indent=2)+"\n")
    print(dict(totals))


if __name__ == "__main__":
    main()

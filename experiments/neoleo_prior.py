"""Replay the six 003 bodies with a field-only opening and one prior-episode seat."""
import argparse
import gzip
import hashlib
import json
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor
from itertools import takewhile
from pathlib import Path
from tempfile import TemporaryDirectory

from neoleo_silence import SCENES

ARMS = {"field": ["--field-opening"], "prior": [], "mute": ["--mute-episode", "3"],
        "off": ["--off"]}


def run(binary, corpus, lines, *flags):
    result = subprocess.run([binary, "--corpus", corpus, *flags], text=True,
                            input="\n".join(lines) + "\n", capture_output=True, check=True)
    answers = result.stdout.splitlines()
    assert len(answers) == len(lines)
    return answers


def trial(binary, corpus, archived):
    old, new, probe = SCENES[archived["scene"]]
    assert probe == archived["probe"]
    records = []
    arms = {}
    with TemporaryDirectory() as temp:
        snapshot = Path(temp) / "body"
        warmup = run(binary, corpus, archived["inputs"], "--assembly-002", "--seed",
                     str(archived["seed"]), "--save", snapshot)
        assert warmup == archived["warmup"]
        checksum = hashlib.sha256(snapshot.read_bytes()).hexdigest()
        assert checksum == archived["checksum"]
        for arm, flags in ARMS.items():
            trace = Path(temp) / arm
            answer, = run(binary, corpus, [probe], "--load", snapshot, "--trace", trace, *flags)
            events = [json.loads(line) for line in trace.read_text().splitlines()]
            assert events and events[0]["opening"]
            prefix = list(takewhile(lambda e: e["opening"], events))
            assert all(e["turn"] == 5 and e["prior_id"] == (0 if arm == "field" else 3)
                       for e in events)
            eligible = [e for e in events if not e["opening"]]
            for e in events:
                if e["opening"]:
                    assert e["delta"] == 0 and e["active"] == 0 and e["base_top"] == e["voted_top"]
                assert abs(e["delta"] - sum(s["contribution"] for s in e["seats"])) < 1e-6
                records.append({"scene": archived["scene"], "seed": archived["seed"], "arm": arm, **e})
            votes = [s for e in eligible for s in e["seats"] if s["episode"] == 3 and s["gate"] > 0]
            if arm == "mute":
                assert not votes
            words = re.findall(r"[a-z]+", answer.lower())
            arms[arm] = dict(answer=answer, opening_ids=[e["selected"] for e in prefix],
                             choices=len(events), eligible=len(eligible), correction_seats=len(votes),
                             nonzero_votes=sum(s["contribution"] != 0 for s in votes),
                             subject=archived["scene"] in words, updated=new in words, previous=old in words)
        assert all(a["opening_ids"] == arms["off"]["opening_ids"] for a in arms.values())
        assert hashlib.sha256(snapshot.read_bytes()).hexdigest() == checksum
    return dict(scene=archived["scene"], seed=archived["seed"], checksum=checksum, probe=probe,
                inputs=archived["inputs"], warmup=warmup, arms=arms), records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--binary", type=Path, default=Path("neoleo"))
    parser.add_argument("--corpus", type=Path, default=Path("leo.txt"))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    archived = json.loads((Path(__file__).parent / "neoleo_003/answers.json").read_text())
    with ThreadPoolExecutor(max_workers=3) as pool:
        jobs = [pool.submit(trial, args.binary.resolve(), args.corpus.resolve(), row) for row in archived]
        results = [job.result() for job in jobs]
    trials = [row for row, _ in results]
    traces = b"".join((json.dumps(event, separators=(",", ":")) + "\n").encode()
                      for _, records in results for event in records)
    (args.output / "choices.jsonl.gz").write_bytes(gzip.compress(traces, mtime=0))
    totals = {}
    for arm in ARMS:
        rows = [t["arms"][arm] for t in trials]
        totals[arm] = {k: sum(row[k] for row in rows) for k in
                       ("choices", "eligible", "correction_seats", "nonzero_votes", "subject", "updated", "previous")}
        totals[arm]["replies_with_correction_seat"] = sum(row["correction_seats"] > 0 for row in rows)
        totals[arm]["replies_different_from_prior"] = sum(
            t["arms"][arm]["answer"] != t["arms"]["prior"]["answer"] for t in trials)
    for name, data in [("answers", trials), ("summary", totals)]:
        (args.output / (name + ".json")).write_text(json.dumps(data, indent=2) + "\n")
    print(json.dumps(totals, indent=2))


if __name__ == "__main__":
    main()

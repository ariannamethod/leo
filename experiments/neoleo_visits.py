"""Recreate four visits to one Neo Leo and withdraw earlier voices from matched turns."""
import argparse
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
import gzip
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from neoleo_experience import run

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "experiments/neoleo_006"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def choices(path):
    return [json.loads(line) for line in path.read_bytes().splitlines()]


def inspect(binary, corpus, snapshot):
    result = subprocess.run([binary, "inspect", snapshot, "--corpus", corpus],
                            text=True, capture_output=True, check=True)
    return json.loads(result.stdout)


def without_choice_number(events):
    return [{k: v for k, v in event.items() if k != "choice"} for event in events]


def compare_turn(binary, corpus, parent, ticks, inputs, index, source, live_events, live_reply):
    with TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        before = tmp / "before"
        run(binary, corpus, inputs[:index], "--load", parent, "--idle-before", str(ticks), "--save", before)
        runs = {}
        traces = {}
        for arm, flags in (("intact", []), ("withdrawn", ["--mute-episode", str(source)])):
            trace = tmp / arm
            (reply,), _ = run(binary, corpus, [inputs[index]], "--load", before, "--trace", trace, *flags)
            records = choices(trace)
            votes = [seat["contribution"] for e in records for seat in e["seats"]
                     if seat["episode"] == source and seat["gate"] > 0]
            runs[arm] = dict(reply=reply, choices=len(records), nonzero_votes=sum(v != 0 for v in votes))
            traces[arm] = records
        assert live_reply == runs["intact"]["reply"]
        assert without_choice_number(live_events) == without_choice_number(traces["intact"])
        assert runs["intact"]["nonzero_votes"] and not runs["withdrawn"]["nonzero_votes"]
        return dict(turn=live_events[0]["turn"], muted_episode=source, before_sha256=digest(before), arms=runs), traces


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--binary", type=Path, default=ROOT / "neoleo")
    parser.add_argument("--corpus", type=Path, default=ROOT / "leo.txt")
    args = parser.parse_args()
    binary, corpus = args.binary.resolve(), args.corpus.resolve()
    spec = json.loads((ARCHIVE / "visits.json").read_text())
    assert digest(corpus) == spec["corpus_sha256"]
    args.output.mkdir(parents=True, exist_ok=False)
    visits, probes = [], []
    previous_turn = 0
    parent = None
    with (args.output / "choices.jsonl.gz").open("wb") as raw, \
            gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0) as log, \
            ThreadPoolExecutor(max_workers=2) as pool:
        def record(visit, arm, events):
            for event in events:
                item = {"visit": visit, "arm": arm, **event}
                log.write((json.dumps(item, separators=(",", ":")) + "\n").encode())

        for visit in spec["visits"]:
            number, ticks = visit["visit"], visit["idle_ticks"]
            inputs = [p["human"] for p in visit["conversation"]]
            expected = [p["leo"] for p in visit["conversation"]]
            snapshot = args.output / f"visit-{number}.neostate"
            flags = ["--load", parent] if parent else ["--seed", str(spec["birth_seed"])]
            trace = args.output / f"visit-{number}.jsonl"
            replies, sleeps = run(binary, corpus, inputs, *flags, "--idle-before", str(ticks),
                                  "--save", snapshot, "--trace", trace)
            assert replies == expected and digest(snapshot) == visit["snapshot_sha256"]
            events = choices(trace)
            record(number, "live", events)
            trace.unlink()
            state = inspect(binary, corpus, snapshot)
            assert digest(snapshot) == visit["snapshot_sha256"]
            visits.append(dict(visit=number, snapshot=state, replays=sleeps))
            if parent:
                grouped = defaultdict(list)
                for event in events:
                    grouped[event["turn"]].append(event)
                for index, reply in enumerate(replies):
                    turn = previous_turn + index + 1
                    group = grouped[turn]
                    if not group:
                        continue
                    source = group[0]["prior_id"]
                    if 0 < source <= previous_turn and any(
                        seat["episode"] == source and seat["contribution"] != 0
                        for e in group for seat in e["seats"]
                    ):
                        job = pool.submit(compare_turn, binary, corpus, parent, ticks, inputs,
                                          index, source, group, reply)
                        probes.append((number, job))
            previous_turn += len(inputs)
            parent = snapshot
        result = []
        for number, job in probes:
            comparison, traces = job.result()
            result.append(dict(visit=number, **comparison))
            for arm, events in traces.items():
                record(number, arm, events)
    assert gzip.decompress((ARCHIVE / "visit-4.neostate.gz").read_bytes()) == parent.read_bytes()
    changes = sum(p["arms"]["intact"]["reply"] != p["arms"]["withdrawn"]["reply"] for p in result)
    summary = dict(visits=visits, probes=result, eligible_turns=len(result), changed_replies=changes)
    (args.output / "receipts.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(f"{previous_turn} turns, {len(visits)} visits, {changes}/{len(result)} withdrawal changes")


if __name__ == "__main__":
    main()

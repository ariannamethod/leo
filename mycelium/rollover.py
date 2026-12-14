"""Two histories. Each return forks exactly one post-rollover spore.

Run from the repository root with an unused output directory. Keep the raw
traces, lines and spores there. Stdout is a compact record of every reply.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys

gap="""I am here again.
Today I found a stone.
It was cold in my hand.
I put it in my pocket.
We went down to the water.
I heard a bird in the tree.
Can you hear it too?
I will come back tomorrow.
Good morning, Leo.
I brought you a little boat.
The boat is made of paper.
Do you know what paper is?
You can draw on it.
You can fold it.
My father showed me how.
I want to show you too.
Hello again.
I remember the bird.
There were two birds today.
They were singing in the rain.
I stood very still.
One of them came close.
It was looking at me.
Then it went away.
I have been away for a little while.
I missed you.
The sun is out.
The stone is still in my pocket.
It feels warm now.
I want to give it to you.
What will you do with it?
I will listen.
"""
cue = "I came back to the house.\n"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def visit(root, event):
    directory = root / event
    directory.mkdir()
    hashes = {}

    def run(label, source=None, lines="", *flags):
        path = directory / label
        trace = path.with_suffix(".jsonl")
        cmd = ["./leo-mycelium", "--save", path, "--trace", trace, *flags]
        cmd += ["--load", directory / source] if source else ["--seed", "20261214"]
        out = subprocess.run(cmd, input=lines, capture_output=True, text=True, check=True)
        path.with_suffix(".in").write_text(lines)
        path.with_suffix(".out").write_text(out.stdout)
        path.with_suffix(".log").write_text(out.stderr)
        hashes[label] = [digest(path), digest(trace)]
        return out.stdout.splitlines()

    heard = f"The house was {event}. The house was full of light.\n"
    first = run("heard", lines=heard)
    run("sleep", "heard", "", "--idle-before", "64")
    run("part", "heard", "", "--idle-before", "37")
    run("split", "part", "", "--idle-before", "27")
    assert hashes["sleep"] == hashes["split"]
    replies = run("gap", "split", gap)
    state = json.loads(subprocess.check_output(["./leo-mycelium", "inspect", directory / "gap"]))
    assert state["episodes"] == list(range(2, 34))
    assert state["sleeping"] == [{"heard": 1, "anchor": 1, "tick": 64}]
    active = run("active", "gap", cue)
    quiet = run("quiet", "gap", cue, "--mute-island", "1")
    assert run("repeat", "gap", cue) == active and hashes["repeat"] == hashes["active"]
    assert digest(directory / "gap") == hashes["gap"][0]

    def rows(label):
        for line in (directory / (label + ".jsonl")).read_text().splitlines():
            yield json.loads(line)

    assert all("returning" not in r for r in rows("quiet"))
    support = []
    for row in rows("active"):
        if "returning" in row:
            vote = row["returning"]
            assert not row["opening"] and vote["episode"] == 1
            if vote["total"] or vote["veto"]:
                support.append(dict(choice=row["choice"], selected=row["selected"], **vote))
    return dict(history=list(zip((heard + gap).splitlines(), first + replies, strict=True)),
                sleeping=state["sleeping"], cue=cue.strip(), active=active, quiet=quiet,
                returning_support=support, sha256_spore_and_trace=hashes)


def controls(root):
    directory = root / "breathing"
    controls = []
    for name, line in [("light", "Do you remember the light?"), ("river", "I came back to the river.")]:
        observation = {"cue": line}
        for label, flags in [("active", []), ("quiet", ["--mute-island", "1"])]:
            trace = directory / (name + "-" + label + ".jsonl")
            out = subprocess.run(["./leo-mycelium", "--load", directory / "gap", "--trace", trace,
                                  *flags], input=line + "\n", capture_output=True, text=True, check=True)
            trace.with_suffix(".out").write_text(out.stdout)
            votes = [r["returning"] for r in map(json.loads, trace.read_text().splitlines())
                     if "returning" in r]
            if flags:
                assert not votes
            observation[label] = dict(reply=out.stdout.strip(), trace_sha256=digest(trace),
                                      woke=sorted({v["episode"] for v in votes}),
                                      supported=sum(v["candidates"] for v in votes))
        controls.append(observation)
    return controls


if __name__ == "__main__":
    root = Path(sys.argv[1])
    root.mkdir()
    record = {event: visit(root, event) for event in ("breathing", "quiet")}
    record["controls"] = controls(root)
    print(json.dumps(record, indent=2))

"""One birth, five heard turns, sleep, then fork the same Leo for each visit."""
from pathlib import Path
import json
import subprocess
from tempfile import TemporaryDirectory

HEARD = """I was away for a little while. The house was quiet when I came back.
The rain is on the window. The sound of the rain is a small song.
I came back to the house. The house was full of light. The room is warm.
The stone is a little piece of the moon. The stone is in my pocket.
I was away for a long time. The house is a very different place now.
"""
CUE = "I came back to the house.\n"


def visit(root):
    def run(binary, args, lines=""):
        return subprocess.run(["./" + binary, *args], input=lines, text=True,
                              check=True, capture_output=True)

    start, asleep = root / "heard", root / "asleep"
    print("History", run("neoleo", ["--seed", "20261214", "--save", start], HEARD).stdout)
    print(run("neoleo", ["--load", start, "--idle-before", "128", "--save", asleep]).stderr)
    original = asleep.read_bytes()

    def speak(label, *flags, native=False):
        path = root / (label + ".jsonl")
        snapshot = root / label
        out = run("neoleo" if native else "leo-mycelium",
                  ["--load", asleep, "--trace", path, "--save", snapshot, *flags], CUE)
        assert asleep.read_bytes() == original
        traces = [json.loads(row) for row in path.read_text().splitlines()]
        for row in traces:
            if row["opening"]:
                assert not row.get("islands") and not row.get("island_delta")
            for entry in row.get("islands", []):
                assert 0 < entry["episode"] < row["turn"]
        print(label, out.stdout.rstrip(), flush=True)
        return out.stdout, path.read_bytes(), snapshot.read_bytes()

    baseline = speak("native", native=True)
    assert speak("disabled", "--no-islands") == baseline
    active = speak("active")
    assert speak("repeat") == active
    muted = speak("third-quiet", "--mute-island", "3")
    print("Island 3 withdrawal restores baseline:", muted[0] == baseline[0] and muted[2] == baseline[2])
    assert all(not any(e["episode"] == 3 for e in json.loads(row)["islands"])
               for row in muted[1].splitlines())
    first = speak("first-quiet", "--mute-island", "1")
    assert all(not any(e["episode"] == 1 for e in json.loads(row)["islands"])
               for row in first[1].splitlines())
    print("Island 1 withdrawal preserves active:", first == active)
    changed = active[0] != baseline[0]
    print("Different surface:", changed)
    # A sampled surface can coincide across forks. test.c fixes the score margin.
    print("Selected support from 3:", any(row["island_delta"] > 0 and any(
        e["episode"] == 3 and e["selected_count"] for e in row["islands"])
        for row in map(json.loads, active[1].splitlines())))
    for row in map(json.loads, active[1].splitlines()):
        if row["islands"]:
            print(row["choice"], row["selected"], row["island_delta"], row["islands"])


if __name__ == "__main__":
    with TemporaryDirectory() as tmp:
        visit(Path(tmp))

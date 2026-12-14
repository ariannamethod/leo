"""Exercise native spores across a replay boundary and a full ring turn."""
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


def check(root):
    corpus = root / "small"
    corpus.write_text("Leo is here. The bell rings. The room is warm. " * 12)

    def run(binary, *args, lines="", reject=False):
        proc = subprocess.run(["./" + binary, *args, "--corpus", corpus],
                              input=lines, text=True, capture_output=True)
        assert (proc.returncode != 0) == reject, (proc.args, proc.stderr)
        return proc.stdout

    def inspect(path):
        return json.loads(run("leo-mycelium", "inspect", path))

    born, whole, split, resumed, native, disabled, rolled = (
        root / x for x in ("born", "whole", "split", "resumed", "native", "disabled", "rolled"))
    run("neoleo", "--seed", "42", "--save", born, lines="The bell rings.\nThe bell rings.\n")
    assert not inspect(born)["sleeping"]
    sleep = ["--load", born, "--idle-before", "128"]
    run("leo-mycelium", *sleep, "--save", whole)
    run("leo-mycelium", "--load", born, "--idle-before", "73", "--save", split)
    run("leo-mycelium", "--load", split, "--idle-before", "55", "--save", resumed)
    assert whole.read_bytes() == resumed.read_bytes()
    tapes = inspect(whole)["sleeping"]
    assert sorted(t["heard"] for t in tapes) == [1, 2]
    assert len({t["anchor"] for t in tapes}) == 1
    assert all(t["tick"] == 128 and t["anchor"] in (1, 2) for t in tapes)
    run("neoleo", *sleep, "--save", native)
    run("leo-mycelium", *sleep, "--no-islands", "--save", disabled)
    assert disabled.read_bytes() == native.read_bytes()
    run("leo-mycelium", *sleep, "--no-consolidation", "--save", root / "awake")
    assert not inspect(root / "awake")["sleeping"]
    run("leo-mycelium", "--load", whole, "--save", rolled, lines="Leo is here.\n" * 32)
    info = inspect(rolled)
    assert info["episodes"] == list(range(3, 35))
    assert info["sleeping"] == inspect(whole)["sleeping"]

    for i, flags in enumerate([[], ["--no-islands"], ["--no-episodes"], ["--off"],
                               ["--mute-island", "2"], ["--mute-episode", "2"]]):
        trace = root / str(i)
        run("leo-mycelium", "--load", rolled, *flags, "--trace", trace, lines="The bell rings.\n")
        rows = [json.loads(line) for line in trace.read_text().splitlines()]
        assert rows and all("returning" not in row for row in rows if row["opening"])
        returned = [row["returning"]["episode"] for row in rows if "returning" in row]
        assert set(returned) == (set() if flags else {2})

    damaged = root / "damaged"
    data = bytearray(whole.read_bytes())
    data[-100] ^= 1
    damaged.write_bytes(data)
    run("leo-mycelium", "inspect", damaged, reject=True)
    run("neoleo", "inspect", whole, reject=True)


if __name__ == "__main__":
    with TemporaryDirectory() as tmp:
        check(Path(tmp))
    print("Sleep, split resume, ring rollover, withdrawal and spore integrity passed.")

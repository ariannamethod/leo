"""Exercise native idle ticks through the standalone CLI and persisted state."""
import json
from pathlib import Path
from struct import Struct
import subprocess
from tempfile import TemporaryDirectory

HEADER = Struct("@8s4I5Q2I")
FOOTER = Struct("@8s4I3Q")


def inspect(path):
    data = path.read_bytes()
    header = HEADER.unpack_from(data)
    _, version, _, _, size, offset, _, _ = FOOTER.unpack_from(data, len(data)-FOOTER.size)
    assert version == 2 and offset + size + FOOTER.size == len(data)
    return header, data[offset:offset+size], data[HEADER.size:offset]


with TemporaryDirectory() as tmp:
    root = Path(tmp)
    corpus = root/"corpus.txt"
    corpus.write_text("Leo is here. The bell rings. The room is warm. " * 12)
    def run(args, lines="", check=True):
        return subprocess.run(["./neoleo", "--corpus", corpus, *args], input=lines,
                              capture_output=True, text=True, check=check)
    start, single, resumed = [root/x for x in ("start","single","resumed")]
    run(["--seed", "42", "--save", start], "I am here.\nThe bell rings.\n")
    run(["--load", start, "--idle-before", "0", "--save", single])
    run(["--load", start, "--idle-before", "128", "--save", resumed])
    a, memory_a, body_a = inspect(single)
    b, memory_b, body_b = inspect(resumed)
    assert b[7] == a[7] + 128 and b[6] == a[6] and b[9] == a[9]
    assert memory_a != memory_b and body_a != body_b
    body_only = root/"body-only"
    run(["--load", start, "--idle-before", "128", "--no-consolidation", "--save", body_only])
    _, control_memory, control_body = inspect(body_only)
    assert control_memory == memory_a and control_body == body_b
    split, whole = root/"split", root/"whole"
    run(["--load", start, "--idle-before", "73", "--save", split])
    run(["--load", split, "--idle-before", "55", "--save", whole])
    assert whole.read_bytes() == resumed.read_bytes()
    prompt = "I am here again.\n"
    direct = run(["--load", start, "--idle-before", "128"], prompt).stdout
    assert direct == run(["--load", resumed], prompt).stdout
    assert run(["--load", start], prompt).stdout == run(["--load", start, "--idle-before", "0"], prompt).stdout
    assert run(["--idle-before", "4097"], check=False).returncode == 2
    def inspect_cli(path, *args, check=True):
        return subprocess.run(["./neoleo", "inspect", path, *args], input="One more turn.\n",
                              capture_output=True, text=True, check=check)

    stored = resumed.read_bytes()
    report = json.loads(inspect_cli(resumed, "--corpus", corpus).stdout)
    assert resumed.read_bytes() == stored
    assert report["turns"] == report["human_turns"] == 2 and report["inner_ticks"] == 128
    assert report["episodes"] == [1, 2] and len(report["reader_associations"]) == 4
    ring = root/"ring"
    run(["--seed", "42", "--save", ring], "The room is warm.\n" * 34)
    assert json.loads(inspect_cli(ring, "--corpus", corpus).stdout)["episodes"] == list(range(3, 35))
    damaged = root/"damaged"
    damaged.write_bytes(stored[:-1])
    rejected = inspect_cli(damaged, "--corpus", corpus, check=False)
    assert rejected.returncode and not rejected.stdout
    assert inspect_cli(resumed, "--save", root/"unwritten", check=False).returncode == 2
    assert not (root/"unwritten").exists()
print("Neo Leo idle: clock, body, consolidation, split sleep, RNG and resumed reply pass.")

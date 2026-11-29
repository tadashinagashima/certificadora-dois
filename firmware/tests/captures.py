"""Deterministic capture gestures with noise, short vacancies and alternative victims."""

from pathlib import Path
from collections import Counter
import random, sys
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import terminal

rng = random.Random(1236)
counts = Counter()
with terminal.connection(SimpleNamespace(sim=Path(sys.argv[1]), port=None)) as (w, r):

    def cmd(s):
        return terminal.request(w, r, s)[0]

    for i in range(96):
        if i:
            cmd("finish")
            off = next(
                v
                for v in terminal.request(w, r, "status")
                if v.startswith("SAVE_PENDING")
            )
            cmd("saved " + off.split()[1])
        assert cmd("new ambiguous").startswith("OK")
        cmd("sync")
        lines = terminal.request(w, r, "status")
        mask = int(
            next(v for v in lines if v.startswith("OCC"))
            .split("observed=")[1]
            .split()[0],
            16,
        )
        target, other = (1, 56) if rng.randrange(2) else (56, 1)

        def touch(n, on, ms):
            global mask
            if on:
                mask |= 1 << n
            else:
                mask &= ~(1 << n)
            assert cmd(f"raw {mask:016x}") == "OK raw"
            assert cmd(f"wait {ms}") == "OK wait"

        ms = lambda: rng.randrange(2, 12) * 25
        case = i % 4
        if case == 0:  # Clean capture, both removal orders and variable hand speed.
            order = [0, target]
            rng.shuffle(order)
            for sq in order:
                touch(sq, False, ms())
            touch(target, True, ms())
        else:
            touch(0, False, ms())
            if (
                case == 1
            ):  # A single scan cannot distinguish a contact fault from a quick lift.
                touch(target, False, 25)
                touch(target, True, ms())
            elif (
                case == 2
            ):  # False competing target is stable, real vacancy lasts one scan.
                touch(other, False, ms())
                touch(other, True, ms())
                touch(target, False, 25)
                touch(target, True, ms())
            else:  # Dropped piece and a correction after Enter.
                touch(other, False, ms())
                touch(other, True, ms())
                touch(18, True, ms())
                assert cmd("confirm") in ("CONFIRM Incomplete", "CONFIRM NoLegalMatch")
                touch(18, False, ms())
                touch(target, False, 25)
                touch(target, True, ms())
        v = cmd("confirm")
        assert v == ("CONFIRM Accepted" if case == 0 else "CONFIRM VerifyCapture"), (
            i,
            v,
        )
        counts[v] += 1
        if v != "CONFIRM Accepted":
            touch(target, False, ms())
            touch(target, True, ms())
            cmd("wait 600")
            assert " plies=1 " in cmd("status")
        pgn = " ".join(terminal.request(w, r, "pgn"))
        assert ("Rxb1" if target == 1 else "Rxa8+") in pgn, (i, pgn)
print(dict(counts), "96 destinos conferidos pelo SAN")

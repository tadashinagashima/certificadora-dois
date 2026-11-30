import sys
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import terminal

with terminal.connection(SimpleNamespace(sim=Path(sys.argv[1]), port=None)) as (w, r):

    def cmd(line):
        return terminal.request(w, r, line)

    def act(line):
        assert cmd(line)[0].startswith("OK"), line
        cmd("wait 800")

    def start(scenario="start"):
        status = cmd("status")
        if " plies=0 " not in status[0] and not status[0].startswith("STATE Finished"):
            assert cmd("new " + scenario) == ["ERROR ActiveGame"]
            act("finish")
        for line in cmd("status"):
            if line.startswith("SAVE_PENDING "):
                act("saved " + line.split()[1])
        act("new " + scenario)
        act("sync")

    def state(plies, name="Tracking"):
        status = cmd("status")
        assert (
            status[0].startswith("STATE " + name + " ")
            and f" plies={plies} " in status[0]
        ), status

    def move(src, dst):
        act("lift " + src)
        act("place " + dst)

    def confirm(result="Accepted"):
        assert cmd("confirm")[0] == "CONFIRM " + result

    start()
    act("lift e2")
    state(0)
    act("place e2")
    state(0)
    assert " frames=0 " in cmd("status")[0]
    for retired in ("mode cpu", "mode local", "maquina", "local", "5"):
        assert cmd(retired) == ["ERROR Command"]
    assert cmd("4") == ["OK mode cpu"]
    move("e2", "e4")
    state(0)
    confirm()
    state(1)
    suggestion = next(x[4:] for x in cmd("status") if x.startswith("CPU "))
    src, dst = suggestion.split(">")
    wrong = "a6" if dst != "a6" else "h6"
    move(src, wrong)
    state(1)
    assert cmd("confirm")[0] in ("CONFIRM NoLegalMatch", "CONFIRM UnexpectedMove")
    state(1)
    act("lift " + wrong)
    cmd("place " + dst)
    cmd("wait 400")
    state(1)
    cmd("wait 125")
    state(2)
    assert cmd("4") == ["OK mode local"]
    state(2)
    assert "MODE local" in cmd("status")
    start()
    move("e2", "e4")
    confirm()
    assert cmd("4") == ["OK mode cpu"]
    src, dst = next(x[4:] for x in cmd("status") if x.startswith("CPU ")).split(">")
    act("lift " + src)
    state(1)
    act("place " + src)
    state(1)
    assert cmd("4") == ["OK mode local"]
    move(src, dst)
    state(1)
    confirm()
    state(2)

    # Cross a legal intermediate square, then overlap two destination reeds.
    start()
    act("lift e2")
    cmd("place e3")
    cmd("wait 250")
    state(0)
    cmd("lift e3")
    cmd("place d3")
    act("place e4")
    state(0)
    confirm("NoLegalMatch")
    act("lift d3")
    confirm()
    state(1)
    assert "1. e4 *" in cmd("pgn")

    # A target restored before the mover was lifted is not capture evidence.
    start("ambiguous")
    act("place c3")
    act("lift a8")
    act("place a8")
    act("lift a1")
    act("lift c3")
    state(0)
    confirm("VerifyCapture")
    act("sync")
    act("lift b1")
    move("a1", "b1")
    confirm()
    state(1)
    assert "Rxb1" in " ".join(cmd("pgn"))

    # A stable false candidate must not outrank a one-scan vacancy on the other target.
    start("ambiguous")
    act("lift a1")
    act("lift a8")
    act("place a8")
    occ = next(x for x in cmd("status") if x.startswith("OCC "))
    mask = int(occ.split("observed=")[1].split()[0], 16)
    cmd(f"raw {mask & ~2:016x}")
    cmd("wait 25")
    cmd(f"raw {mask:016x}")
    cmd("wait 600")
    confirm("VerifyCapture")
    confirm("VerifyCapture")
    act("lift b1")
    act("place b1")
    state(1)
    assert "Rxb1" in " ".join(cmd("pgn"))

    # A rejected or abandoned stop invalidates earlier landings, even if the
    # correction leaves the same origin empty and the real capture was too fast.
    for rejected in (True, False):
        start("ambiguous")
        act("lift a1")
        act("lift a8")
        act("place a8")
        act("place c3")
        if rejected:
            assert cmd("confirm")[0] in ("CONFIRM Incomplete", "CONFIRM NoLegalMatch")
        act("lift c3")
        confirm("VerifyCapture")
        act("lift b1")
        act("place b1")
        state(1)
        assert "Rxb1" in " ".join(cmd("pgn"))

    # A second touch cannot authorize an ambiguous capture.
    start("ambiguous")
    for square in ("a1", "a8", "b1"):
        act("lift " + square)
    cmd("place a8")
    act("place b1")
    state(0)
    confirm("VerifyCapture")
    act("lift a8")
    confirm("Incomplete")
    act("place a8")
    state(1)
    assert "Rxa8+" in " ".join(cmd("pgn"))

    start()
    move("e2", "d3")
    state(0)
    act("interrupt")
    act("observe ffff00001000efff")  # e2 -> e4 during an actual acquisition outage
    state(0, "AwaitingPosition")
    act("sync")
    state(0)

    start("castle_w")
    move("e1", "g1")
    state(0)
    act("lift h1")
    state(0)
    act("place f1")
    confirm()
    state(1)
    assert "O-O" in " ".join(cmd("pgn"))
    for victim_first in (False, True):
        start("ep_w")
        if victim_first:
            act("lift d5")
        move("e5", "d6")
        if not victim_first:
            state(0)
            act("lift d5")
        confirm()
        state(1)
        assert "exd6" in " ".join(cmd("pgn"))
    start()
    move("e2", "e4")
    confirm()
    move("d7", "d5")
    confirm()
    act("lift d5")
    state(2)
    move("e4", "d5")
    confirm()
    state(3)
    assert "exd5" in " ".join(cmd("pgn"))
    start("promotion_w")
    move("a7", "a8")
    state(0, "AwaitingPromotion")
    act("t")
    state(1)
    assert "a8=R" in " ".join(cmd("pgn"))
    start()
    for src, dst in (("f2", "f3"), ("e7", "e5"), ("g2", "g4"), ("d8", "h4")):
        move(src, dst)
        confirm()
    state(4, "Finished")
    assert any(line.startswith("SAVE_PENDING ") for line in cmd("status"))
    assert "1. f3 e5 2. g4 Qh4# 0-1" in cmd("pgn")

    def acknowledge():
        offer = next(line for line in cmd("status") if line.startswith("SAVE_PENDING "))
        act("saved " + offer.split()[1])

    assert cmd("tutorial roque")[0] == "ERROR SavePending"
    acknowledge()
    for lesson in ("roque", "promocao", "en-passant"):
        act("tutorial " + lesson)
        act("sync")
        assert "MODE tutorial" in cmd("status")
        if lesson == "roque":
            move("e1", "d1")
            confirm("UnexpectedMove")
            act("tutorial restart")
            act("sync")
            for king, rook in (
                (("e1", "g1"), ("h1", "f1")),
                (("e8", "c8"), ("a8", "d8")),
            ):
                move(*king)
                move(*rook)
                confirm()
        elif lesson == "promocao":
            move("a7", "a8")
            state(0, "AwaitingPromotion")
            assert cmd("D") == ["ERROR Promotion"]
            state(0, "AwaitingPromotion")
            act("T")
        else:
            move("d7", "d5")
            confirm()
            move("e5", "d6")
            act("lift d5")
            confirm()
        assert cmd("status")[0].startswith("STATE Finished")
        assert '[SetUp "1"]' in cmd("pgn")
        assert not any(line.startswith("SAVE_PENDING") for line in cmd("status"))
    print("Enter, restauração, movimentos especiais, máquina, tutoriais e PGN OK")

"""Exercise a PSP_TEST_NEW_GAME build in private, disposable PPSSPP installations."""
import math
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
pbp = Path(sys.argv[1]).resolve()
emulator = root / ".port/ppsspp/app/bin/PPSSPPHeadless"
assets = root / ".port/tmp/ppsspp_full_game/memstick/PSP/GAME/SHOCKOLATE/res"
scratch = root / ".port/tmp"
env = dict(os.environ, HOME=str(root / ".port/home"), TMPDIR=str(scratch),
           XDG_CACHE_HOME=str(root / ".port/cache"), XDG_CONFIG_HOME=str(root / ".port/home/config"),
           XDG_DATA_HOME=str(root / ".port/home/data"))


def check(fault):
    with tempfile.TemporaryDirectory(dir=scratch) as folder:
        game = Path(folder) / "PSP/GAME/SHOCKOLATE"
        game.mkdir(parents=True)
        shutil.copyfile(pbp, game / "EBOOT.PBP")
        shutil.copytree(assets, game / "res")
        if not fault:
            # An existing installation may still request a desktop resolution.
            (game / "prefs.txt").write_text("video-mode = 3\nhalf-resolution = yes\n")
        if fault:
            path = game / "res/data" / fault
            with path.open("r+b") as stream:
                stream.truncate(path.stat().st_size - 1)
        run = subprocess.run([emulator, "--memstick=" + folder, game / "EBOOT.PBP"],
                             env=env, timeout=35, capture_output=True)
        trace = (game / "psp_boot.log").read_text()
        label = fault or "normal"
        (root / ".port/logs" / ("boot31-" + label + ".log")).write_text(trace)
        assert run.returncode == 0, run.stderr[-400:]
        assert "test: New Game" in trace
        if fault:
            assert fault.lower() + " directory mode=0 result=-3" in trace
            assert "game: presented" not in trace and not (game / "CurrentGame.dat").exists()
        else:
            assert "game: presented" in trace and "test: loop complete" in trace
            assert trace.index("map: version") < trace.index("map: restore objects") < trace.index("map: close") < trace.index("game: presented")
            assert "display: 320x200 -> 480x272" in trace
            views = re.findall(r"projection: (\d+)x(\d+) angles=(\d+),(\d+)", trace)
            assert [(int(w), int(h)) for w, h, _, _ in views] == [(268, 108), (320, 200), (268, 108)], views
            for w, h, horizontal, vertical in views:
                # Preserve vertical framing of an 80-degree horizontal view on a 4:3 display.
                tangent = math.tan(math.radians(40)) * 3 / 4
                expected_x = math.degrees(2 * math.atan(tangent * 480 / 272))
                expected_y = math.degrees(2 * math.atan(tangent * 320 / 200 * int(h) / int(w)))
                assert abs(int(horizontal) * 360 / 65536 - expected_x) < 0.1
                assert abs(int(vertical) * 360 / 65536 - expected_y) < 0.1
            sample = re.search(r"perf frames=(\d+) draws=(\d+) fps=([\d.]+) us avg=(\d+) p95=(\d+) max=(\d+) "
                               r"render=(\d+) physics=(\d+) submit=(\d+) ge_wait=(\d+) swap=(\d+)", trace)
            assert sample, trace[-500:]
            frames, draws, fps, avg, p95, maximum, render, physics, submit, ge, swap = map(float, sample.groups())
            assert frames >= draws > 0 and 0 < p95 <= maximum and avg <= maximum
            assert abs(fps - 1000000 / avg) < 0.2
            # Exercise a real 10-byte ObjRef at a non-word-aligned address.
            assert any("halfword comparison" in line and "offsets=2," in line for line in trace.splitlines())
            assert "peak=4" in trace and "result=-" not in trace
            for count in (418, 314, 651, 16):
                assert f"entries={count}\n" in trace
            assert (game / "CurrentGame.dat").read_bytes() == (game / "res/data/ARCHIVE.DAT").read_bytes()
        print("PASS", label, flush=True)


for fixture in (None, "OBJART3.RES", "HANDART.RES", "TEXTURE.RES", "OBJART2.RES"):
    check(fixture)

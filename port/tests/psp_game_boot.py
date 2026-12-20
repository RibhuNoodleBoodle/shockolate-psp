"""Exercise a PSP_TEST_NEW_GAME build in private, disposable PPSSPP installations."""
import os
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
            # Exercise a real 10-byte ObjRef at a non-word-aligned address.
            assert any("halfword comparison" in line and "offsets=2," in line for line in trace.splitlines())
            assert "peak=4" in trace and "result=-" not in trace
            for count in (418, 314, 651, 16):
                assert f"entries={count}\n" in trace
            assert (game / "CurrentGame.dat").read_bytes() == (game / "res/data/ARCHIVE.DAT").read_bytes()
        print("PASS", label, flush=True)


for fixture in (None, "OBJART3.RES", "HANDART.RES", "TEXTURE.RES", "OBJART2.RES"):
    check(fixture)

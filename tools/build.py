"""Builds game\\ (the playable folder) from the original disc's files.

Sources:
- the Italian DVD's image (Singles2.iso): the InstallShield cabinets hold the 1.0 game (allFiles) and the two
  languages with their own films and voices (italian, IntEnglish); Misc\\ on the disc is the complete 1.3 update;
- the game's exe, version 1.4 (PE time stamp 0x455b3a70): the port knows this one only.

    python -I tools\\build.py [--iso <iso>] [--exe <Singles2.exe>] [--d3dx <d3dx9_28.dll>] [--out game] [--port]

Needs Pillow and 7-Zip.

The Italian files go in the game's own folders, what the other languages have of their own in Lang\\<language>\\:
the port gives the game the chosen one's.
"""
import argparse
import hashlib
import shutil
import struct
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SEVEN_ZIP = Path(r"C:\Program Files\7-Zip\7z.exe")
EXE_MD5 = "d65a963ae9000fb0c1ec987b646de862"
LANGUAGES = [("italian", "."), ("IntEnglish", "Lang/English")]     # the game wants one language in its own folders
TEXT_LANGUAGES = ["French", "German", "Spanish", "Hungarian"]   # their dictionaries are in Config\\ already
LANG_CFG = ("Translator\r\n{{\r\n\tdictionary = lang{0}.cfg\r\n\tmissing = lang{0}MissingWords.cfg\r\n"
            "\tsearchPaths = searchPaths.cfg\r\n}}\r\n")
NOT_FROM_DISC = {"protect.dll", "singles2.exe", "patch.url"}    # Misc\: the 1.3 exe and its copy protection, a link
# the best characters and room shadows from the first start (the game's own defaults suit a card of 2005)
USER_CFG = "Graphic\r\n{\r\n\tcharacterDetail = 3\r\n\tlightMapSize = 4096\r\n}\r\n"
VERSION_CFG = "System\r\n{\r\n\tversion = 1.4\r\n}\r\n"
D3DX = "d3dx9_28.dll"         # Microsoft's DirectX runtime of December 2005: the game does not start without it
LOGO = Path("Texture") / "guiLogoSingles"
PORT_FILES = [("wrapper/build/out/Release/d3d9.dll", "d3d9.dll"),
              ("launcher/build/Release/Singles2TripleTrouble.exe", "Singles2TripleTrouble.exe"),
              ("wrapper/Singles2Revived.ini", "Singles2Revived.ini"),
              ("docs/README-Revived.txt", "README-Revived.txt")]


def unpack(iso: Path, disc: Path, cab: Path) -> None:
    """The disc's cabinets and Misc\\ into extracted\\ (once)."""
    if not (disc / "data1.hdr").exists():
        print(f"unpacking {iso}...")
        subprocess.run([str(SEVEN_ZIP), "x", "-y", f"-o{disc}", str(iso)], check=True, stdout=subprocess.DEVNULL)
    if not (cab / "allFiles").exists():
        print("unpacking the installer's cabinets...")
        subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "is6cab.py"), str(disc), str(cab)], check=True)


def copy_tree(src: Path, dst: Path, skip=frozenset()) -> int:
    """Copies what is new or different; the names keep the case of the files already there."""
    n = 0
    for f in sorted(p for p in src.rglob("*") if p.is_file()):
        rel = f.relative_to(src)
        if len(rel.parts) == 1 and rel.name.lower() in skip:
            continue
        out = dst / rel
        if out.exists() and out.stat().st_size == f.stat().st_size and out.read_bytes() == f.read_bytes():
            continue
        out.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(f, out)
        n += 1
    return n


def logo_dds(png: Path, dds: Path, subtitle: bool) -> None:
    """The menu's logo as the .dds that the game would make from the .png at its first start, whatever the language.
    The disc has the Italian one only: the other languages' is without "Cuori in affitto", the picture's upper part."""
    logo = Image.open(png).convert("RGBA")
    if not subtitle:
        logo.paste((0, 0, 0, 0), (0, 0, 512, 160))
    head = struct.pack("<4s7I44x", b"DDS ", 124, 0xA1007, 512, 512, 0x100000, 0, 1)
    head += struct.pack("<2I4x5I", 32, 0x41, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000)
    head += struct.pack("<I16x", 0x401008)
    dds.parent.mkdir(parents=True, exist_ok=True)
    dds.write_bytes(head + logo.tobytes("raw", "BGRA"))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--iso", type=Path, default=ROOT / "cd_images" / "Singles2.iso")
    ap.add_argument("--exe", type=Path, default=ROOT / "decomp" / "singles2" / "Singles2.exe")
    ap.add_argument("--d3dx", type=Path, default=Path(r"C:\Windows\SysWOW64") / D3DX, help=f"the 32-bit {D3DX}")
    ap.add_argument("--out", type=Path, default=ROOT / "game", help="the game folder to make (default game)")
    ap.add_argument("--port", action="store_true", help="also copy the port's DLL, launcher, default ini and readme")
    args = ap.parse_args()

    md5 = hashlib.md5(args.exe.read_bytes()).hexdigest() if args.exe.exists() else None
    if md5 != EXE_MD5:
        print(f"{args.exe}: not the exe the port knows (md5 {md5}, expected {EXE_MD5})", file=sys.stderr)
        return 1
    if not args.d3dx.exists():
        print(f"{args.d3dx} missing: it comes with Microsoft's DirectX End-User Runtimes (June 2010)", file=sys.stderr)
        return 1
    disc, cab, game = ROOT / "extracted" / "disc", ROOT / "extracted" / "cab", args.out
    unpack(args.iso, disc, cab)

    game.mkdir(parents=True, exist_ok=True)
    # the 1.3 update over the 1.0 files: decided here, so that a second run copies nothing
    misc = disc / "Misc"
    newer = {p.relative_to(misc).as_posix().lower() for p in misc.rglob("*") if p.is_file()}
    n = 0
    for f in sorted(p for p in (cab / "allFiles").rglob("*") if p.is_file()):
        rel = f.relative_to(cab / "allFiles")
        if rel.as_posix().lower() in newer:
            continue
        out = game / rel
        if not (out.exists() and out.stat().st_size == f.stat().st_size):
            out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, out)
            n += 1
    n += copy_tree(misc, game, NOT_FROM_DISC)
    for group, name in LANGUAGES:
        n += copy_tree(cab / group, game / name)
    for name in TEXT_LANGUAGES:
        cfg = game / "Lang" / name / "Config" / "gameLang.cfg"
        cfg.parent.mkdir(parents=True, exist_ok=True)
        cfg.write_bytes(LANG_CFG.format(name).encode())
    png, dds = game / LOGO.with_suffix(".png"), LOGO.with_suffix(".dds")
    logo_dds(png, game / dds, subtitle=True)
    logo_dds(png, game / "Lang" / "English" / dds, subtitle=False)
    shutil.copyfile(args.d3dx, game / D3DX)
    shutil.copyfile(args.exe, game / "Singles2.exe")
    (game / "Config" / "version.cfg").write_bytes(VERSION_CFG.encode())
    user = game / "Config" / "user.cfg"
    if not user.exists():
        user.write_bytes(USER_CFG.encode())
    (game / "Screenshots").mkdir(exist_ok=True)
    print(f"{game}: {n} files copied")

    if args.port:
        for rel, name in PORT_FILES:
            f = ROOT / rel
            if not f.exists():
                print(f"missing {rel}: run build.bat", file=sys.stderr)
                return 1
            shutil.copyfile(f, game / name)
        print("port files copied")
    return 0


if __name__ == "__main__":
    sys.exit(main())

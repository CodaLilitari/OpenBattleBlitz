"""Compatibility wrapper for the native, source-verified scoreboard generator."""
import argparse
from pathlib import Path
import subprocess
import sys

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="New output directory outside the checkout")
    parser.add_argument("--source", type=Path, required=True, help="Original ZIP, game.dcr or game folder")
    parser.add_argument("--scale", choices=("2", "3", "4"), default="2")
    parser.add_argument("--tool", type=Path, help="Path to bb_setup if built outside the checkout")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    name = "bb_setup.exe" if sys.platform == "win32" else "bb_setup"
    tool = args.tool or (root / name if (root / name).is_file() else root / "build" / name)
    if not tool.is_file():
        parser.error("Build bb_setup or use --tool to point to it.")
    sys.exit(subprocess.call([tool.resolve(), "digits", args.source, args.directory, args.scale]))

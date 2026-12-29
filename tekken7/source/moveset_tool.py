"""Tekken 7 moveset extractor, swapper, and mod packager launcher."""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

import typer

app = typer.Typer(help="Tekken 7 moveset extractor, editor, and mod packager.")

ADAPTER_DIR = Path(__file__).resolve().parent
EXTRACTOR_DIR = ADAPTER_DIR / "extractor"
WORKBENCH_ROOT = ADAPTER_DIR.parent.parent
GAME_WIN64 = Path(os.environ.get("TEKKEN7_DIR", r"C:\Path\To\TEKKEN 7")) / "TekkenGame" / "Binaries" / "Win64"


@app.command()
def extractor() -> None:
    """Launch TekkenMovesetExtractor GUI (configured for your Tekken 7 binary)."""
    script = EXTRACTOR_DIR / "GUI_TekkenMovesetExtractor.py"
    subprocess.Popen([sys.executable, str(script)], cwd=str(EXTRACTOR_DIR))
    typer.echo(f"Launched {script}")


@app.command()
def editor() -> None:
    """Launch TekkenMovesetEditor GUI."""
    script = EXTRACTOR_DIR / "GUI_TekkenMovesetEditor.py"
    subprocess.Popen([sys.executable, str(script)], cwd=str(EXTRACTOR_DIR))
    typer.echo(f"Launched {script}")


@app.command()
def animator() -> None:
    """Launch TekkenAnimationEditor GUI for per-frame bone/pose animation editing."""
    script = EXTRACTOR_DIR / "GUI_TekkenAnimationEditor.py"
    subprocess.Popen([sys.executable, str(script)], cwd=str(EXTRACTOR_DIR))
    typer.echo(f"Launched {script}")


@app.command()
def toggle(
    enable: bool = typer.Option(None, "--enable/--disable", help="Enable or disable T7Hook loader (xinput1_3.dll)."),
) -> None:
    """Toggle T7Hook on or off cleanly without touching original Tekken 7 files."""
    active = GAME_WIN64 / "xinput1_3.dll"
    disabled = GAME_WIN64 / "xinput1_3.dll.disabled"
    if enable is None:
        enable = not active.exists()
    if enable:
        if disabled.exists() and not active.exists():
            disabled.rename(active)
        typer.echo("T7Hook is ENABLED (xinput1_3.dll active).")
    else:
        if active.exists():
            active.rename(disabled)
        typer.echo("T7Hook is DISABLED (xinput1_3.dll.disabled; vanilla Tekken 7).")


@app.command("package-mod")
def package_mod(
    name: str = typer.Argument(..., help="Mod preset name (without .json) from T7Hook_Movesets."),
) -> None:
    """Package a saved T7Hook_Movesets preset + T7Hook into output/tekken7/<name>."""
    preset = GAME_WIN64 / "T7Hook_Movesets" / f"{name}.json"
    if not preset.exists():
        typer.echo(f"Preset not found: {preset}", err=True)
        raise typer.Exit(code=1)

    out_dir = WORKBENCH_ROOT / "output" / "tekken7" / f"mod_{name}"
    (out_dir / "T7Hook_Movesets").mkdir(parents=True, exist_ok=True)
    shutil.copy2(preset, out_dir / "T7Hook_Movesets" / preset.name)

    for fname in ("xinput1_3.dll", "T7Hook.asi", "T7Hook.ini"):
        src = GAME_WIN64 / fname
        if src.exists():
            shutil.copy2(src, out_dir / fname)

    typer.echo(f"Packaged Tekken 7 mod at {out_dir}")


if __name__ == "__main__":
    app()

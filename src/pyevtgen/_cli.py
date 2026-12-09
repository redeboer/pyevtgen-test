# cspell:ignore savez
"""Command line interface to generate decays and phase space and write them to files.

Writing HepMC files requires `pyhepmc <https://scikit-hep.org/pyhepmc>`_.
"""

from __future__ import annotations

import os
import secrets
import sys
from collections import Counter
from contextlib import AbstractContextManager, contextmanager, nullcontext
from importlib.metadata import version
from pathlib import Path
from typing import TYPE_CHECKING, Annotated, NoReturn

import numpy as np
import typer

if TYPE_CHECKING:
    from collections.abc import Generator

    from pyevtgen import Decays, EvtGen

HEPMC_SUFFIXES = (".hepmc", ".hepmc3")
"""File name suffixes of HepMC files, optionally followed by a compression suffix."""

app = typer.Typer(
    name="pyevtgen",
    help="Generate decays with EvtGen and write them to files.",
    context_settings={"help_option_names": ["-h", "--help"]},
    no_args_is_help=True,
    pretty_exceptions_enable=False,
)

Seed = Annotated[
    int | None,
    typer.Option(
        help="Seed of the random engine. A random seed is drawn if not given."
    ),
]
Verbose = Annotated[
    bool,
    typer.Option("--verbose", "-v", help="Show the log output of EvtGen and Pythia8."),
]


def main() -> None:
    app(prog_name="pyevtgen")


def _show_version(value: bool) -> None:
    if value:
        typer.echo(version("pyevtgen"))
        raise typer.Exit


@app.callback()
def _options(
    show_version: Annotated[
        bool,
        typer.Option(
            "--version",
            callback=_show_version,
            is_eager=True,
            help="Show the version of pyevtgen.",
        ),
    ] = False,
) -> None:
    """Generate decays with EvtGen and write them to files."""
    del show_version


@app.command()
def generate(
    particle: Annotated[
        str, typer.Argument(help="Name of the decaying particle, like B0.")
    ],
    n: Annotated[int, typer.Option("-n", min=0, help="Number of decays.")] = 1000,
    output: Annotated[
        Path | None,
        typer.Option(
            "--output",
            "-o",
            help="HepMC file (.hepmc3 or .hepmc, optionally compressed like "
            ".hepmc3.gz) or NumPy file (.npz) with the arrays of pyevtgen.Decays. "
            "Without it, the most frequent final states are printed.",
        ),
    ] = None,
    decay_file: Annotated[
        list[Path] | None,
        typer.Option(
            exists=True,
            dir_okay=False,
            help="User decay file that overrides the decay table. Can be repeated.",
        ),
    ] = None,
    momentum: Annotated[
        tuple[float, float, float],
        typer.Option(metavar="PX PY PZ", help="Momentum of the parent in GeV."),
    ] = (0.0, 0.0, 0.0),
    fsr: Annotated[
        bool,
        typer.Option(
            help="Simulate final-state radiation with the QED shower of Vincia."
        ),
    ] = False,
    seed: Seed = None,
    verbose: Verbose = False,
) -> None:
    """Decay particles with EvtGen and write the decay trees to a file."""
    from pyevtgen import EvtPDL, EvtVector4R, generate_decays  # ruff: ignore[import-outside-top-level]

    hepmc = output is not None and _is_hepmc(output)
    if hepmc:
        _require_pyhepmc()
    elif output is not None and output.suffix != ".npz":
        _exit(f"Unsupported output file {output}, use .hepmc3, .hepmc or .npz")
    with _logging(verbose):
        evtgen = _evtgen(_seed(seed), fsr=fsr)
        for path in decay_file or []:
            evtgen.readUDecay(str(path))
        evt_id = EvtPDL.getId(particle)
        if evt_id.getId() < 0:
            _exit(f"Unknown particle {particle!r}")
        energy = np.hypot(EvtPDL.getMeanMass(evt_id), np.linalg.norm(momentum))
        p4 = EvtVector4R(energy, *momentum)
        decays = generate_decays(evtgen, evt_id, n, p4)
    if output is None:
        _print_final_states(decays)
    elif hepmc:
        _write_hepmc(decays, output)
    else:
        np.savez(output, **vars(decays))


@app.command("phase-space")
def phase_space(
    parent_mass: Annotated[float, typer.Argument(help="Parent mass in GeV.")],
    masses: Annotated[
        list[float], typer.Argument(help="Masses of the daughters in GeV.")
    ],
    output: Annotated[Path, typer.Option("--output", "-o", help="NumPy file (.npz).")],
    n: Annotated[int, typer.Option("-n", min=0, help="Number of events.")] = 1000,
    seed: Seed = None,
) -> None:
    """Generate n-body phase space in the parent rest frame.

    The four-momenta are written with shape (n, daughters, 4) to a NumPy file.
    """
    from pyevtgen import phase_space  # ruff: ignore[import-outside-top-level]

    if output.suffix != ".npz":
        _exit(f"Unsupported output file {output}, use .npz")
    try:
        momenta = phase_space(parent_mass, masses, n, seed=_seed(seed))
    except ValueError as error:
        _exit(str(error))
    np.savez(output, momenta=momenta)


@app.command()
def particle(
    names: Annotated[list[str], typer.Argument(help="Particle names, like D0.")],
    verbose: Verbose = False,
) -> None:
    """Print the properties of particles in the particle table."""
    from pyevtgen import EvtPDL, EvtSpinType  # ruff: ignore[import-outside-top-level]

    with _logging(verbose):
        _evtgen(_seed(None))
    for name in names:
        evt_id = EvtPDL.getId(name)
        if evt_id.getId() < 0:
            _exit(f"Unknown particle {name!r}")
        spin2 = EvtSpinType.getSpin2(EvtPDL.getSpinType(evt_id))
        typer.echo(
            f"{name}\n"
            f"  PDG ID   {EvtPDL.getStdHep(evt_id)}\n"
            f"  mass     {EvtPDL.getMeanMass(evt_id):.6g} GeV\n"
            f"  width    {EvtPDL.getWidth(evt_id):.6g} GeV\n"
            f"  c*tau    {EvtPDL.getctau(evt_id):.6g} mm\n"
            f"  charge   {EvtPDL.chg3(evt_id) / 3:g}\n"
            f"  spin     {spin2 / 2:g}"
        )


def _seed(seed: int | None) -> int:
    return secrets.randbits(32) if seed is None else seed


def _evtgen(seed: int, *, fsr: bool = False) -> EvtGen:
    from pyevtgen import (  # ruff: ignore[import-outside-top-level]
        DECAY_FILE,
        PARTICLE_TABLE,
        PYTHIA8_XML_DIR,
        EvtExternalGenList,
        EvtGen,
        EvtMTRandomEngine,
    )

    gen_list = EvtExternalGenList(
        convertPythiaCodes=False,
        pythiaXmlDir=str(PYTHIA8_XML_DIR),
        photonType="gamma",
        useEvtGenRandom=True,
    )
    return EvtGen(
        [str(DECAY_FILE)],
        str(PARTICLE_TABLE),
        EvtMTRandomEngine(seed),
        gen_list.getVinciaQEDModel() if fsr else None,
        gen_list.getListOfModels(),
        1,
    )


def _is_hepmc(path: Path) -> bool:
    suffixes = [suffix.lower() for suffix in path.suffixes]
    return any(suffix in HEPMC_SUFFIXES for suffix in suffixes[-2:])


def _require_pyhepmc() -> None:
    try:
        import pyhepmc  # ruff: ignore[import-outside-top-level, unused-import]
    except ImportError:
        _exit("Writing HepMC files requires pyhepmc: pip install pyevtgen[hepmc]")


def _write_hepmc(decays: Decays, path: Path) -> None:
    import pyhepmc  # ruff: ignore[import-outside-top-level]

    with pyhepmc.open(path, "w") as output:
        for event in range(decays.n_events):
            output.write(decays.to_hepmc(event))


def _print_final_states(decays: Decays) -> None:
    from pyevtgen import EvtPDL  # ruff: ignore[import-outside-top-level]

    names = [EvtPDL.name(EvtPDL.getEntry(i)) for i in range(EvtPDL.entries())]
    final = decays.is_final
    states: list[list[str]] = [[] for _ in range(decays.n_events)]
    events = decays.event[final].tolist()
    for event, index in zip(events, decays.id[final].tolist(), strict=True):
        states[event].append(names[index])
    counts = Counter(" ".join(state) for state in states)
    typer.echo("fraction  final state")
    for state, count in counts.most_common(10):
        typer.echo(f"{count / decays.n_events:8.2%}  {state}")


@contextmanager
def _quiet() -> Generator[None]:
    """Discard what C++ code writes to the standard output."""
    sys.stdout.flush()
    original = os.dup(1)
    try:
        with Path(os.devnull).open("w") as devnull:
            os.dup2(devnull.fileno(), 1)
            yield
    finally:
        sys.stdout.flush()
        os.dup2(original, 1)
        os.close(original)


def _logging(verbose: bool) -> AbstractContextManager[None]:
    return nullcontext() if verbose else _quiet()


def _exit(message: str) -> NoReturn:
    typer.echo(f"pyevtgen: error: {message}", err=True)
    raise typer.Exit(code=2)

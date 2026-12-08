<!-- cspell:ignore direnv kpipi scikit -->

# pyevtgen

[![Spelling checked](https://img.shields.io/badge/cspell-checked-brightgreen.svg)](https://github.com/streetsidesoftware/cspell/tree/main/packages/cspell)
[![code style: prettier](https://img.shields.io/badge/code_style-prettier-ff69b4.svg?style=flat-square)](https://github.com/prettier/prettier)
[![uv](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/astral-sh/uv/main/assets/badge/v0.json)](https://github.com/astral-sh/uv)
[![Ruff](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/charliermarsh/ruff/main/assets/badge/v2.json)](https://github.com/astral-sh/ruff)
[![ty](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/astral-sh/ty/main/assets/badge/v0.json)](https://github.com/astral-sh/ty)
[![Pixi Badge](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/prefix-dev/pixi/main/assets/badge/v0.json)](https://pixi.sh)

Python bindings for [EvtGen](https://gitlab.cern.ch/evtgen/evtgen), the Monte Carlo generator for particle decays, in particular weak decays of heavy-flavor hadrons.

The wheels are self-contained: EvtGen 3.0.1, HepMC 3.3.1 and Pythia 8.318 are compiled statically into the extension module, and the package ships EvtGen's default decay table (`DECAY.DEC`), its particle table (`evt.pdl`) and the Pythia8 data that the `PYTHIA` decay model needs. No ROOT installation or environment variables are required.

> [!NOTE]
> This is an unofficial package that is not maintained by the EvtGen authors.

## Installation

```shell
pip install pyevtgen
```

Wheels are built for Linux (x86_64, aarch64) and macOS (arm64, x86_64) for Python 3.11 and newer: one wheel for Python 3.11 and one stable ABI (`abi3`) wheel for Python 3.12 and newer. There are also wheels for [Pyodide](https://pyodide.org), which runs Python in the browser through WebAssembly.

## Usage

The classes and methods have the same names as in the [EvtGen](https://gitlab.cern.ch/evtgen/evtgen) C++ API, so EvtGen's documentation and C++ examples carry over to Python. EvtGen is set up with the decay table, particle table and Pythia8 data that ship with the package:

```python
from pyevtgen import *

engine = EvtMTRandomEngine(42)
gen_list = EvtExternalGenList(False, str(PYTHIA8_XML_DIR), "gamma", True)
evtgen = EvtGen(
    [str(DECAY_FILE)], str(PARTICLE_TABLE), engine, None, gen_list.getListOfModels(), 1
)
```

As in C++, a particle is created with `EvtParticleFactory` and decayed with `EvtGen.generateDecay()`. Unlike in C++, Python owns the decay tree: it is deleted once no particle of it is referenced anymore, so there is no need to call `deleteTree()`.

```python
evt_id = EvtPDL.getId("B0")
p4 = EvtVector4R(EvtPDL.getMeanMass(evt_id), 0, 0, 0)
parent = EvtParticleFactory.particleFactory(evt_id, p4)
parent.setDiagonalSpinDensity()
evtgen.generateDecay(parent)
print(parent.treeStr())
for i in range(parent.getNDaug()):
    daughter = parent.getDaug(i)
    print(daughter.getName(), list(daughter.getP4Lab()))
```

The package mirrors the C++ API rather than adding a layer of its own on top, including the vectors, tensors and spinors that decay models use, like `EvtVector4C`, `EvtTensor4C` and `EvtDiracSpinor`. Selecting decay channels or collecting results is left to small functions in your own code, as shown in the [documentation](https://redeboer.github.io/pyevtgen-test). Where Python has protocols for it, they are added next to the C++ methods: vectors support arithmetic, iteration and indexing, `EvtComplex` values are Python `complex` numbers, and `EvtId` can be compared and hashed.

The methods of `EvtPDL` and `EvtVector4R` that compute a number, as well as `boostTo()` and `rotateEuler()`, also accept NumPy arrays under the same names. They then loop in C++ and broadcast their arguments like NumPy, for instance `EvtVector4R.mass(p4)` for an array `p4` of shape `(..., 4)`, or `EvtPDL.getMeanMass(ids)` for an array of particle indices.

Two functions and a command line interface go beyond the C++ API. `generate_decays()` decays many particles in a loop in C++ and returns their decay trees as flat arrays. `phase_space()` loops over `EvtGenKine::PhaseSpace` in C++. It needs no `EvtGen` instance or decay table, and returns an array of shape `(n_events, n_daughters, 4)`:

```python
from pyevtgen import phase_space

momenta = phase_space(3.097, [0.135, 0.14, 0.14], n=10_000, seed=0)
```

With [pyhepmc](https://scikit-hep.org/pyhepmc) installed (`pip install pyevtgen[hepmc]`), `Decays.to_hepmc()` converts the decay trees into HepMC events, the standard input of detector simulation and analysis tools. The `pyevtgen` command line interface writes them to files without any Python code:

```shell
pyevtgen generate B0 -n 10000 --momentum 0 0 5 --seed 1 -o b0.hepmc3.gz
pyevtgen generate J/psi -n 10000 --fsr -o jpsi.hepmc3.gz
pyevtgen generate D+ -n 10000 --decay-file my.dec -o dplus.npz
pyevtgen phase-space 3.097 0.135 0.14 0.14 -n 10000 -o phase-space.npz
pyevtgen particle J/psi
```

The command is installed together with the package, and `pyevtgen --install-completion` adds tab completion to your shell. [uv](https://docs.astral.sh/uv) runs it without installing it first, for instance with `uvx --from 'pyevtgen[hepmc]' --index https://redeboer.github.io/pyevtgen-test/simple pyevtgen --help`.

Final-state radiation can be simulated with Vincia's QED shower from Pythia8, by passing `gen_list.getVinciaQEDModel()` as the fourth argument of `EvtGen`. It applies to decay channels that carry the `FSR` (or legacy `PHOTOS`) flag in the decay file. PHOTOS++, Tauola++ and Sherpa are not included.

### Limitations

EvtGen stores its particle table, decay table and random engine in global state, so a process can create only one `EvtGen` instance. Reuse it, or call `readUDecay()` to load additional decay files. EvtGen also terminates the process on a malformed decay file, which Python cannot catch as an exception.

## Development

The project builds with [scikit-build-core](https://scikit-build-core.readthedocs.io) and [nanobind](https://nanobind.readthedocs.io). CMake downloads the pinned EvtGen, HepMC3 and Pythia8 sources on the first build, so building from source requires network access and a C++17 compiler.

[Pixi](https://pixi.sh) provides the compilers, CMake, Ninja, uv, and Graphviz for the drawings of HepMC events in the documentation, while [uv](https://docs.astral.sh/uv) manages the Python environment in `.venv`. With [direnv](https://direnv.net), the `.envrc` file activates both when you enter the repository.

```shell
pixi run all      # style, tests, package build, and documentation
pixi run test     # build the package and run the tests
pixi run style    # formatters and linters
pixi run build    # source distribution and wheel in dist/
pixi run doc      # documentation with executed notebooks in docs/_build/html
pixi run upgrade  # upgrade lock files and pre-commit hooks
```

uv rebuilds the extension automatically when C++ or CMake sources change. You can also use uv directly with a system C++17 compiler, for instance `uv run pytest`.

The VS Code workspace recommends extensions for the Python and C++ tooling. For C++, [clangd](https://clangd.llvm.org) reads `build/compile_commands.json`, which the first local build creates. `src/pyevtgen/_core.pyi` is generated by nanobind on every build and committed, so that type checkers can resolve the extension module.

To update a dependency, change its version and SHA256 hash in `CMakeLists.txt`.

Every Monday, the `evtgen-update.yml` workflow checks whether EvtGen has published a new release. If so, it opens a pull request that updates the pinned version and lists the remaining steps, like the headers used by the bindings that changed, or a Pythia8 version that EvtGen recommends. Pull requests that a workflow opens with the default `GITHUB_TOKEN` do not trigger CI, so store a fine-grained personal access token or a GitHub App token with permission to write contents and pull requests as the `EVTGEN_UPDATE_TOKEN` secret.

## Releases

Publishing a GitHub release triggers the `wheels.yml` workflow, which builds the source distribution and wheels with [cibuildwheel](https://cibuildwheel.pypa.io) and uploads them to PyPI through [trusted publishing](https://docs.pypi.org/trusted-publishers). The version is derived from the Git tag. Before the first release, register a pending trusted publisher for the `pyevtgen` project on PyPI with workflow `wheels.yml` and environment `PyPI`, and create that environment in the GitHub repository settings.

## Documentation and development builds

The [documentation](https://redeboer.github.io/pyevtgen-test) shows how to use all features through executed notebooks. It is hosted on GitHub Pages for every version, together with a package index of all releases. Each tag builds the wheels, attaches them to a GitHub release once they pass their tests, and publishes the documentation of that version. The installation page of the documentation explains how to install from the index.

## License

This package is distributed under the GNU General Public License v3.0 or later, because it links EvtGen (GPL-3.0-or-later), Pythia8 (GPL-2.0-or-later) and HepMC3 (LGPL-3.0-or-later). Their license texts are included in the wheels.

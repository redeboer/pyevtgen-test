# /// script
# [tool.marimo.runtime]
# auto_instantiate = true
# ///
import marimo

__generated_with = "0.25.2"
app = marimo.App(width="medium", app_title="Decay files")


@app.cell(hide_code=True)
def _():
    import marimo as mo

    return (mo,)


@app.cell(hide_code=True)
def _(mo):
    mo.md(r"""
    # Decay files

    A user decay file overrides entries of the default decay table. Edit the model in the file below, for instance `D_DALITZ` or `PHSP`, and the Dalitz plot updates. EvtGen stops the program on a malformed decay file, so reload the page if the notebook stops responding.
    """)


@app.cell(hide_code=True)
async def _():
    import sys

    package_index = None
    if sys.platform == "emscripten":
        # Prefer the index that is hosted on the same site as this app, so that a
        # local build of the documentation uses its own wheels. Python runs in a
        # web worker, whose location is a script inside the notebook directory.
        import re

        import js
        import micropip
        from pyodide.http import pyfetch

        _site = str(js.location.href).split("/notebooks/")[0]
        # Install the version that the documentation was built with
        _requirements = ["pyevtgen"]
        try:
            _response = await pyfetch(f"{_site}/_static/documentation_options.js")
            _match = re.search(r"VERSION: '([^']+)'", await _response.string())
            if _match:
                _requirements.insert(0, f"pyevtgen=={_match.group(1)}")
        except OSError:
            pass
        _installed = False
        for _requirement in _requirements:
            for package_index in [
                f"{_site}/simple",
                "https://redeboer.github.io/pyevtgen-test/simple",
            ]:
                try:
                    await micropip.install(_requirement, index_urls=package_index)
                    _installed = True
                    break
                except ValueError:
                    continue
            if _installed:
                break
    pyevtgen_installed = True
    return package_index, pyevtgen_installed


@app.cell(hide_code=True)
def _(mo, pyevtgen_installed):
    assert pyevtgen_installed
    from importlib.metadata import version

    import matplotlib.pyplot as plt
    import numpy as np

    import pyevtgen

    mo.md(
        f"Running pyevtgen {version('pyevtgen')} with EvtGen {pyevtgen.EVTGEN_VERSION}."
    )
    return np, plt, pyevtgen


@app.cell
def _(pyevtgen):
    from pyevtgen import (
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
    evtgen = EvtGen(
        [str(DECAY_FILE)],
        str(PARTICLE_TABLE),
        EvtMTRandomEngine(42),
        None,
        gen_list.getListOfModels(),
        1,
    )
    NAMES = [
        pyevtgen.EvtPDL.name(pyevtgen.EvtPDL.getEntry(i))
        for i in range(pyevtgen.EvtPDL.entries())
    ]
    return NAMES, evtgen


@app.cell
def _(mo):
    decay_file = mo.ui.code_editor(
        value="Decay D+\n1.0 K- pi+ pi+ D_DALITZ;\nEnddecay\nEnd\n",
        label="User decay file",
        min_height=100,
    )
    decay_file
    return (decay_file,)


@app.cell
def _(decay_file, evtgen, np, plt, pyevtgen):
    from pathlib import Path
    from tempfile import mkdtemp

    path = Path(mkdtemp()) / "user.dec"
    path.write_text(decay_file.value)
    evtgen.readUDecay(str(path))
    decays = pyevtgen.generate_decays(evtgen, "D+", n=20_000)
    first = decays.first_daughter[decays.event_offsets[:-1]]
    momenta = decays.p4[first[:, np.newaxis] + np.arange(3)]
    fig, ax = plt.subplots(figsize=(4.5, 4))
    ax.hist2d(
        pyevtgen.EvtVector4R.mass2(momenta[:, 0] + momenta[:, 1]),
        pyevtgen.EvtVector4R.mass2(momenta[:, 0] + momenta[:, 2]),
        bins=60,
        cmin=1,
    )
    ax.set_xlabel(r"$m^2(K^-\pi^+_1)$ [GeV$^2$]")
    ax.set_ylabel(r"$m^2(K^-\pi^+_2)$ [GeV$^2$]")
    fig


if __name__ == "__main__":
    app.run()

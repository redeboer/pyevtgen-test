# /// script
# [tool.marimo.runtime]
# auto_instantiate = true
# ///
import marimo

__generated_with = "0.25.2"
app = marimo.App(width="medium", app_title="Generating decays")


@app.cell(hide_code=True)
def _():
    import marimo as mo

    return (mo,)


@app.cell(hide_code=True)
def _(mo):
    mo.md(r"""
    # Generating decays

    This notebook decays particles with the full EvtGen decay table. Setting up `EvtGen` reads the decay table and initializes Pythia8, which can take a while in the browser.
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
    particle = mo.ui.dropdown(
        options=["D*+", "D0", "D+", "B0", "B+", "J/psi", "Lambda_c+", "tau-"],
        value="D*+",
        label="Particle",
    )
    particle
    return (particle,)


@app.cell
def _(evtgen, mo, particle, pyevtgen):
    evt_id = pyevtgen.EvtPDL.getId(particle.value)
    p4 = pyevtgen.EvtVector4R(pyevtgen.EvtPDL.getMeanMass(evt_id), 0, 0, 0)
    parent = pyevtgen.EvtParticleFactory.particleFactory(evt_id, p4)
    parent.setDiagonalSpinDensity()
    evtgen.generateDecay(parent)
    mo.plain_text(parent.treeStr())


@app.cell(hide_code=True)
def _(mo):
    mo.md(r"""
    `generate_decays()` generates many decays in C++ and stores their decay trees in arrays, with one row per particle. The final state of an event consists of its particles without daughters:
    """)


@app.cell
def _(NAMES, evtgen, particle, pyevtgen):
    from collections import Counter

    decays = pyevtgen.generate_decays(evtgen, particle.value, n=5_000)
    final = decays.is_final
    states = [[] for _ in range(decays.n_events)]
    events = decays.event[final].tolist()
    for event, index in zip(events, decays.id[final].tolist(), strict=True):
        states[event].append(NAMES[index])
    Counter(" ".join(state) for state in states).most_common(5)
    return decays, final


@app.cell
def _(NAMES, decays, final, np, plt, pyevtgen):
    momenta = pyevtgen.EvtVector4R.d3mag(decays.p4[final])
    final_names = np.array(NAMES)[decays.id[final]]
    fig, ax = plt.subplots(figsize=(6, 3.5))
    for name in ["pi+", "pi-", "K-", "gamma"]:
        selected = momenta[final_names == name]
        ax.hist(selected, bins=50, range=(0, 2.5), histtype="step", label=name)
    ax.set_xlabel("$|p|$ [GeV]")
    ax.set_yscale("log")
    ax.legend()
    fig


if __name__ == "__main__":
    app.run()

# /// script
# [tool.marimo.runtime]
# auto_instantiate = true
# ///
import marimo

__generated_with = "0.25.2"
app = marimo.App(width="medium", app_title="Phase space")


@app.cell(hide_code=True)
def _():
    import marimo as mo

    return (mo,)


@app.cell(hide_code=True)
def _(mo):
    mo.md(r"""
    # Phase space

    `phase_space()` generates uniform phase space for arbitrary masses. It needs no `EvtGen` instance, so it starts instantly. Change the masses below and the plots update.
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
def _(mo):
    parent_mass = mo.ui.number(
        start=0.1, stop=20.0, step=0.001, value=3.0969, label="Parent mass [GeV]"
    )
    masses = mo.ui.text(value="0.1350, 0.1396, 0.4937", label="Daughter masses [GeV]")
    mo.hstack([parent_mass, masses], justify="start")
    return masses, parent_mass


@app.cell
def _(masses, parent_mass, plt, pyevtgen):
    daughter_masses = [float(mass) for mass in masses.value.split(",")]
    momenta = pyevtgen.phase_space(
        parent_mass.value, daughter_masses, n=100_000, seed=0
    )
    s01 = pyevtgen.EvtVector4R.mass2(momenta[:, 0] + momenta[:, 1])
    s12 = pyevtgen.EvtVector4R.mass2(momenta[:, 1] + momenta[:, 2])
    fig, ax = plt.subplots(figsize=(4.5, 4))
    ax.hist2d(s01, s12, bins=60, cmin=1)
    ax.set_xlabel("$m_{01}^2$ [GeV$^2$]")
    ax.set_ylabel("$m_{12}^2$ [GeV$^2$]")
    fig


@app.cell(hide_code=True)
def _(mo):
    mo.md(r"""
    With more daughters, a single Dalitz plot no longer shows all degrees of freedom. The invariant masses of all pairs give an overview, for instance for a number of pions that you choose:
    """)


@app.cell
def _(mo):
    n_pions = mo.ui.slider(start=3, stop=7, value=5, label="Pions", show_value=True)
    n_pions
    return (n_pions,)


@app.cell
def _(n_pions, plt, pyevtgen):
    from itertools import combinations

    pions = pyevtgen.phase_space(3.0969, [0.1396] * n_pions.value, n=50_000, seed=0)
    fig_pairs, ax_pairs = plt.subplots(figsize=(6, 3.5))
    for i, j in combinations(range(n_pions.value), 2):
        pair = pions[:, i] + pions[:, j]
        ax_pairs.hist(pyevtgen.EvtVector4R.mass(pair), bins=60, histtype="step")
    ax_pairs.set_xlabel(r"$m(\pi\pi)$ [GeV]")
    fig_pairs


if __name__ == "__main__":
    app.run()

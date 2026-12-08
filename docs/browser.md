# Run in the browser

`pyevtgen` also runs in the browser through [Pyodide](https://pyodide.org), which compiles Python to WebAssembly, so nothing has to be installed. Each notebook below opens in two environments. [JupyterLite](https://jupyterlite.readthedocs.io) is a Jupyter environment in which you edit and rerun the cells one by one. [marimo](https://marimo.io) notebooks are reactive: they run all cells when they open, and changing a control or the code of a cell reruns the cells that depend on it.

:::{note}
Each notebook first installs `pyevtgen` from the [package index](install.md#pyodide), which takes a few seconds. Setting up {py:class}`.EvtGen` can take a while in the browser, and a notebook can only create one instance, so restart the kernel or reload the marimo notebook to create another.
:::

## Generating decays

Decay trees, the most frequent final states of a $D^0$, and the momentum spectra of its decay products.

```{jupyterlite} examples/generating-decays.ipynb
:new_tab: True
:new_tab_button_text: Open in JupyterLite
```

<p><a class="btn btn-secondary" href="notebooks/generating-decays/index.html" target="_blank">Open in marimo</a></p>

## Phase space

Dalitz plots and invariant masses of uniform phase space for masses that you choose. This notebook needs no {py:class}`.EvtGen` instance, so it is ready instantly.

```{jupyterlite} examples/phase-space.ipynb
:new_tab: True
:new_tab_button_text: Open in JupyterLite
```

<p><a class="btn btn-secondary" href="notebooks/phase-space/index.html" target="_blank">Open in marimo</a></p>

## Decay files

A user decay file that you can edit to compare the `D_DALITZ` model with uniform phase space.

```{jupyterlite} examples/decay-files.ipynb
:new_tab: True
:new_tab_button_text: Open in JupyterLite
```

<p><a class="btn btn-secondary" href="notebooks/decay-files/index.html" target="_blank">Open in marimo</a></p>

The notebooks are tested in Pyodide whenever the wheels are built, the marimo notebooks in a headless browser.

The [decay explorer](explorer.md) is an interactive app that combines phase space and EvtGen decays with controls instead of code.

```{toctree}
---
hidden:
---
explorer
```

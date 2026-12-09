# User guide

The guides are Jupyter notebooks that are executed whenever the documentation is built. Start with {doc}`basics`, which sets up EvtGen and generates decays with the same classes and methods as in C++. The pages after it cover the information in a decay tree, user decay files that force decay channels, and the particle table.

The second group is about samples and their output. {doc}`phase-space` generates phase space without a decay table, {doc}`arrays` shows the array versions of the EvtGen classes, {doc}`batch` generates whole samples in C++, and {doc}`hepmc` writes them to HepMC files, also from the command line.

The last group goes deeper into EvtGen: its decay tables and polarized decays, the vectors, tensors and spinors that decay models use to compute amplitudes, final-state radiation, and decays with more than three bodies.

```{toctree}
---
caption: Getting started
maxdepth: 1
---
basics
decay-tree
decay-files
particle-properties
```

```{toctree}
---
caption: Samples and output
maxdepth: 1
---
phase-space
arrays
batch
hepmc
```

```{toctree}
---
caption: Decay models and amplitudes
maxdepth: 1
---
evtgen-api
amplitudes
fsr
four-body
```

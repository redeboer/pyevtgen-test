# API

```{eval-rst}
.. automodule:: pyevtgen

.. autofunction:: boostTo

.. autofunction:: rotateEuler

.. autofunction:: cross

.. autofunction:: directProd

.. autofunction:: dirProd

.. autofunction:: dual

.. autofunction:: conj

.. autofunction:: cont

.. autofunction:: cont11

.. autofunction:: cont22

.. autofunction:: eps

.. autofunction:: EvtLeptonVCurrent

.. autofunction:: EvtLeptonACurrent

.. autofunction:: EvtLeptonVACurrent

.. autofunction:: EvtLeptonSCurrent

.. autofunction:: EvtLeptonPCurrent

.. autofunction:: EvtLeptonTCurrent

.. py:data:: DECAY_FILE
   :type: pathlib.Path

   Default EvtGen decay table that is bundled with the package.

.. py:data:: PARTICLE_TABLE
   :type: pathlib.Path

   Default EvtGen particle table that is bundled with the package.

.. py:data:: PYTHIA8_XML_DIR
   :type: pathlib.Path

   Pythia8 settings and particle data, used by EvtGen's ``PYTHIA`` decay model.

.. py:data:: EVTGEN_VERSION
   :type: str

   Release tag of EvtGen that the package is built with.

.. py:data:: HEPMC3_VERSION
   :type: str

   Version of HepMC3 that the package is built with.

.. py:data:: PYTHIA8_VERSION
   :type: str

   Version of Pythia8 that the package is built with.
```

// cspell:ignore getctau ndarray ndim numpy pdt
// Python bindings for EvtGen.
//
// The classes and methods mirror the EvtGen C++ API one to one, with the same
// names, so that EvtGen's documentation and C++ examples carry over to Python.
// Unlike in C++, Python owns the decay trees that EvtParticleFactory creates and
// deletes them once it no longer refers to any of their particles, see
// own_tree(). EvtParticle.deleteTree() is kept for code that follows the C++ API.
//
// Methods that compute numbers from particle ids or four-vectors also accept
// NumPy arrays, see common.hh. Only phase_space() and generate_decays() go
// beyond the C++ API, because looping over events in Python is slow for large
// samples. phase_space() leaves the random engine of EvtGen untouched.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/operators.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/list.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/tuple.h>
#include <nanobind/stl/vector.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <complex>
#include <list>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_set>
#include <vector>

#include "EvtGen/EvtGen.hh"
#include "EvtGenBase/EvtAbsRadCorr.hh"
#include "EvtGenBase/EvtComplex.hh"
#include "EvtGenBase/EvtDecayBase.hh"
#include "EvtGenBase/EvtDecayTable.hh"
#include "EvtGenBase/EvtDiracSpinor.hh"
#include "EvtGenBase/EvtGenKine.hh"
#include "EvtGenBase/EvtId.hh"
#include "EvtGenBase/EvtMTRandomEngine.hh"
#include "EvtGenBase/EvtPDL.hh"
#include "EvtGenBase/EvtParticle.hh"
#include "EvtGenBase/EvtParticleFactory.hh"
#include "EvtGenBase/EvtRandom.hh"
#include "EvtGenBase/EvtRandomEngine.hh"
#include "EvtGenBase/EvtRaritaSchwinger.hh"
#include "EvtGenBase/EvtSimpleRandomEngine.hh"
#include "EvtGenBase/EvtSpinDensity.hh"
#include "EvtGenBase/EvtSpinType.hh"
#include "EvtGenBase/EvtTensor4C.hh"
#include "EvtGenBase/EvtVector4C.hh"
#include "EvtGenBase/EvtVector4R.hh"
#include "EvtGenExternal/EvtExternalGenList.hh"
#include "common.hh"

namespace nb = nanobind;
using namespace nb::literals;

namespace {

// EvtGen keeps its tables in global state and cannot be constructed twice
std::atomic<bool> g_evtgen_constructed{false};

// EvtRandom offers no getter for its engine, so the bindings track the engine
// that EvtGen uses, in order to restore it after phase_space()
thread_local EvtRandomEngine* g_active_engine = nullptr;

void install_engine(EvtRandomEngine* engine) {
    EvtRandom::setRandomEngine(engine);
    g_active_engine = engine;
}

// Same algorithm as EvtMTRandomEngine, whose constructor prints a log message
class QuietMTRandomEngine : public EvtRandomEngine {
  public:
    double random() override { return m_distribution(m_engine); }
    void setSeed(unsigned long seed) override {
        m_engine.seed(static_cast<std::mt19937::result_type>(seed));
        m_seed = seed;
    }
    unsigned long lastSeed() const override { return m_seed; }

  private:
    std::mt19937 m_engine;
    std::uniform_real_distribution<double> m_distribution{0.0, 1.0};
    unsigned long m_seed = 0;
};

class RestoreEngine {
  public:
    RestoreEngine() : m_previous(g_active_engine) {}
    ~RestoreEngine() { EvtRandom::setRandomEngine(m_previous); }
    RestoreEngine(const RestoreEngine&) = delete;
    RestoreEngine& operator=(const RestoreEngine&) = delete;

  private:
    EvtRandomEngine* m_previous;
};

void claim_evtgen() {
    if (g_evtgen_constructed.exchange(true)) {
        throw std::runtime_error(
            "EvtGen has global state and can only be initialized once per "
            "process. Reuse the existing EvtGen instance.");
    }
}

// Roots of the decay trees that Python owns. Each tree is deleted together with
// the Python object of its root. A Python object of a deleted particle must not
// outlive it: nanobind maps C++ addresses to Python objects, and in WebAssembly a
// new Python object can be allocated at the address of a deleted particle, which
// aborts the program. The Python object of each particle therefore keeps that of
// its parent alive, see wrap_particle(), so that the root is the last to go.
std::unordered_set<EvtParticle*> g_owned_trees;

void own_tree(nb::handle root_object) {
    auto* root = nb::inst_ptr<EvtParticle>(root_object);
    if (!g_owned_trees.insert(root).second) {
        return;
    }
    nb::object callback = nb::cpp_function([root](nb::handle ref) {
        g_owned_trees.erase(root);
        root->deleteTree();
        ref.dec_ref();
    });
    nb::weakref(root_object, callback).release();
}

// Python object of a particle of a tree, which keeps the object of its parent alive
nb::object wrap_particle(EvtParticle* p) {
    if (p == nullptr) {
        return nb::none();
    }
    nb::object object = nb::cast(p, nb::rv_policy::reference);
    if (p->getParent() != nullptr) {
        const nb::object parent = wrap_particle(p->getParent());
        nb::keep_alive_obj(object, parent);
    }
    return object;
}

bool is_referenced(EvtParticle* p) {
    if (nb::find(p).is_valid()) {
        return true;
    }
    for (size_t i = 0; i < p->getNDaug(); ++i) {
        if (is_referenced(p->getDaug(static_cast<int>(i)))) {
            return true;
        }
    }
    return false;
}

void detach_referenced_daughters(EvtParticle* p) {
    std::vector<EvtParticle*> daughters;
    bool referenced = false;
    for (size_t i = 0; i < p->getNDaug(); ++i) {
        daughters.push_back(p->getDaug(static_cast<int>(i)));
        referenced = referenced || is_referenced(daughters.back());
    }
    if (!referenced) {
        return;
    }
    p->resetNDaug();
    for (EvtParticle* daughter : daughters) {
        const nb::object object = nb::find(daughter);
        if (object.is_valid()) {
            own_tree(object);
        } else {
            detach_referenced_daughters(daughter);
            daughter->deleteTree();
        }
    }
}

// EvtParticle::deleteDaughters(), but the daughters that Python still refers to
// are detached instead and become trees of their own. EvtGen also deletes the
// daughters of a particle when it decays it again, so the bindings call this
// before, and EvtGen only deletes daughters that Python has not seen.
void delete_daughters(EvtParticle* p, bool keepChannel) {
    detach_referenced_daughters(p);
    p->deleteDaughters(keepChannel);
}

// deleteTree() of C++, which is not needed in Python
void delete_tree(nb::handle self) {
    if (g_owned_trees.count(nb::inst_ptr<EvtParticle>(self)) == 0) {
        throw nb::value_error(
            "deleteTree() can only release a whole tree: call it on the root.");
    }
}

nb::object particle_factory(EvtId id, const EvtVector4R& p4,
                            const std::optional<EvtSpinDensity>& rho) {
    EvtParticle* particle = rho ? EvtParticleFactory::particleFactory(id, p4, *rho)
                                : EvtParticleFactory::particleFactory(id, p4);
    nb::object object = nb::cast(particle, nb::rv_policy::reference);
    own_tree(object);
    return object;
}

std::list<EvtDecayBase*> to_list(const std::vector<EvtDecayBase*>& models) {
    return {models.begin(), models.end()};
}

std::tuple<double, std::vector<EvtVector4R>> phase_space_kine(
    const std::vector<double>& masses, double parent_mass) {
    std::array<double, 30> mass{};
    std::array<EvtVector4R, 30> p4;
    if (masses.size() > mass.size()) {
        throw nb::value_error("EvtGenKine::PhaseSpace supports at most 30 daughters");
    }
    std::copy(masses.begin(), masses.end(), mass.begin());
    const double weight = EvtGenKine::PhaseSpace(static_cast<int>(masses.size()),
                                                 mass.data(), p4.data(), parent_mass);
    return {weight, {p4.begin(), p4.begin() + masses.size()}};
}

using MomentumArray = nb::ndarray<nb::numpy, double, nb::ndim<3>, nb::c_contig>;

MomentumArray phase_space(double parent_mass, const std::vector<double>& masses, size_t n,
                          unsigned long seed) {
    // EvtGenKine::PhaseSpace has no maximum weight for more daughters and takes
    // one-body decays to be at rest with the mass of the daughter.
    constexpr size_t max_daughters = 15;
    if (masses.size() < 2 || masses.size() > max_daughters) {
        throw nb::value_error("Phase space requires 2 to 15 daughters");
    }
    double mass_sum = 0.0;
    for (const double mass : masses) {
        if (!(mass >= 0.0)) {
            throw nb::value_error("Daughter masses must be non-negative");
        }
        mass_sum += mass;
    }
    if (!(parent_mass > mass_sum)) {
        throw nb::value_error("Parent mass must exceed the sum of the daughter masses");
    }
    const size_t n_daughters = masses.size();
    auto* data = new double[n * n_daughters * 4];
    nb::capsule owner(data, [](void* p) noexcept { delete[] static_cast<double*>(p); });
    {
        nb::gil_scoped_release release;
        static thread_local QuietMTRandomEngine engine;
        engine.setSeed(seed);
        const RestoreEngine restore;
        EvtRandom::setRandomEngine(&engine);
        std::array<double, 30> mass{};
        std::copy(masses.begin(), masses.end(), mass.begin());
        std::array<EvtVector4R, 30> p4;
        double* out = data;
        for (size_t i = 0; i < n; ++i) {
            EvtGenKine::PhaseSpace(static_cast<int>(n_daughters), mass.data(), p4.data(),
                                   parent_mass);
            for (size_t j = 0; j < n_daughters; ++j) {
                for (int k = 0; k < 4; ++k) {
                    *out++ = p4[j].get(k);
                }
            }
        }
    }
    return MomentumArray(data, {n, n_daughters, 4}, owner);
}

}  // namespace

NB_MODULE(_core, m) {
    m.doc() = "Bindings to the EvtGen C++ library, with the names of its C++ API.";
    m.attr("EVTGEN_VERSION") = PYEVTGEN_EVTGEN_VERSION;
    m.attr("HEPMC3_VERSION") = PYEVTGEN_HEPMC3_VERSION;
    m.attr("PYTHIA8_VERSION") = PYEVTGEN_PYTHIA8_VERSION;

    nb::class_<EvtId>(m, "EvtId",
                      "Identifier of a particle or alias in the EvtGen tables.\n\n"
                      "Array overloads of EvtPDL take the integer of getId().")
        .def(nb::init<>())
        .def(nb::init<int, int>(), "id"_a, "alias"_a)
        .def("getId", &EvtId::getId)
        .def("getAlias", &EvtId::getAlias)
        .def("isAlias", &EvtId::isAlias)
        .def("isConjugate", &EvtId::isConjugate, "id"_a)
        .def("getName", &EvtId::getName)
        .def("__eq__",
             [](const EvtId& self, nb::handle other) {
                 return nb::isinstance<EvtId>(other) &&
                        self == nb::cast<const EvtId&>(other);
             })
        .def("__lt__", [](const EvtId& self, const EvtId& other) { return self < other; })
        .def("__hash__",
             [](const EvtId& self) { return std::hash<int>()(self.getAlias()); })
        .def("__repr__", [](const EvtId& self) {
            return "EvtId(" + std::to_string(self.getId()) + ", " +
                   std::to_string(self.getAlias()) + ")";
        });

    pyevtgen::bind_vectors(m);

    nb::class_<EvtSpinType> spin_type(m, "EvtSpinType");
    nb::enum_<EvtSpinType::spintype>(spin_type, "spintype")
        .value("SCALAR", EvtSpinType::SCALAR)
        .value("VECTOR", EvtSpinType::VECTOR)
        .value("TENSOR", EvtSpinType::TENSOR)
        .value("DIRAC", EvtSpinType::DIRAC)
        .value("PHOTON", EvtSpinType::PHOTON)
        .value("NEUTRINO", EvtSpinType::NEUTRINO)
        .value("STRING", EvtSpinType::STRING)
        .value("RARITASCHWINGER", EvtSpinType::RARITASCHWINGER)
        .value("SPIN3", EvtSpinType::SPIN3)
        .value("SPIN4", EvtSpinType::SPIN4)
        .value("SPIN5HALF", EvtSpinType::SPIN5HALF)
        .value("SPIN7HALF", EvtSpinType::SPIN7HALF)
        .export_values();
    spin_type.def_static("getSpin2", &EvtSpinType::getSpin2, "stype"_a)
        .def_static("getSpinStates", &EvtSpinType::getSpinStates, "stype"_a);

    // Each getter of a particle property also accepts an integer array of the
    // particle indices of EvtId.getId(), and returns an array
    nb::class_<EvtPDL> pdl(m, "EvtPDL",
                           "Particle data table, with static methods.\n\n"
                           "The methods that take an EvtId also take an integer array of "
                           "the indices that EvtId.getId() returns, and then return an "
                           "array.");
    const auto add_getter = [&pdl](const char* name, auto getter, const char* dtype,
                                   const char* doc = "") {
        pdl.def_static(name, getter, "i"_a, doc);
        const std::string signature = std::string("def ") + name +
                                      "(i: numpy.typing.ArrayLike) -> "
                                      "numpy.typing.NDArray[numpy." +
                                      dtype + "]";
        pdl.def_static(
            name,
            [getter, dtype](nb::handle ids) {
                return pyevtgen::map_ids(getter, ids, dtype);
            },
            "i"_a, nb::sig(signature.c_str()));
    };
    add_getter("getMeanMass", &EvtPDL::getMeanMass, "float64");
    add_getter("getMass", &EvtPDL::getMass, "float64",
               "Sample a mass from the line shape of the particle.");
    add_getter("getMaxMass", &EvtPDL::getMaxMass, "float64");
    add_getter("getMinMass", &EvtPDL::getMinMass, "float64");
    add_getter("getMaxRange", &EvtPDL::getMaxRange, "float64");
    add_getter("getWidth", &EvtPDL::getWidth, "float64");
    add_getter("getctau", &EvtPDL::getctau, "float64");
    add_getter("getStdHep", &EvtPDL::getStdHep, "int64");
    add_getter("getLundKC", &EvtPDL::getLundKC, "int64");
    add_getter("chargeConj", &EvtPDL::chargeConj, "int64");
    add_getter("chg3", &EvtPDL::chg3, "int64");
    add_getter("getSpinType", &EvtPDL::getSpinType, "int64");
    pdl.def_static("read", &EvtPDL::read, "fname"_a)
        .def_static("getId", &EvtPDL::getId, "name"_a,
                    "Look up a particle by name. Returns EvtId(-1, -1) if it is unknown.")
        .def_static("name", &EvtPDL::name, "i"_a)
        .def_static("evtIdFromStdHep", &EvtPDL::evtIdFromStdHep, "stdhep"_a)
        .def_static(
            "evtIdFromStdHep",
            [](nb::handle stdhep) {
                return pyevtgen::map_ids(
                    [](EvtId pdg) { return EvtPDL::evtIdFromStdHep(pdg.getId()); },
                    stdhep, "int64");
            },
            "stdhep"_a,
            nb::sig("def evtIdFromStdHep(stdhep: numpy.typing.ArrayLike) -> "
                    "numpy.typing.NDArray[numpy.int64]"),
            "Particle indices of an array of PDG codes, -1 if unknown.")
        .def_static("evtIdFromLundKC", &EvtPDL::evtIdFromLundKC, "pythiaId"_a)
        .def_static(
            "getRandMass",
            [](EvtId i, std::optional<EvtId> parId, std::vector<EvtId> dauId,
               std::vector<EvtId> othDaugId, double maxMass,
               std::vector<double> dauMasses) {
                EvtId* parent = parId ? &*parId : nullptr;
                return EvtPDL::getRandMass(i, parent, static_cast<int>(dauId.size()),
                                           dauId.data(),
                                           othDaugId.empty() ? nullptr : othDaugId.data(),
                                           maxMass, dauMasses.data());
            },
            "i"_a, "parId"_a.none(), "dauId"_a, "othDaugId"_a, "maxMass"_a, "dauMasses"_a)
        .def_static(
            "getMassProb",
            [](EvtId i, double mass, double massPar, std::vector<double> massDau) {
                return EvtPDL::getMassProb(
                    i, mass, massPar, static_cast<int>(massDau.size()), massDau.data());
            },
            "i"_a, "mass"_a, "massPar"_a, "massDau"_a)
        .def_static("alias", &EvtPDL::alias, "num"_a, "newname"_a)
        .def_static("aliasChgConj", &EvtPDL::aliasChgConj, "a"_a, "abar"_a)
        .def_static("entries", &EvtPDL::entries)
        .def_static("getEntry", &EvtPDL::getEntry, "i"_a)
        .def_static("reSetMass", &EvtPDL::reSetMass, "i"_a, "mass"_a)
        .def_static("reSetWidth", &EvtPDL::reSetWidth, "i"_a, "width"_a)
        .def_static("reSetMassMin", &EvtPDL::reSetMassMin, "i"_a, "mass"_a)
        .def_static("reSetMassMax", &EvtPDL::reSetMassMax, "i"_a, "mass"_a)
        .def_static("reSetBlatt", &EvtPDL::reSetBlatt, "i"_a, "blatt"_a)
        .def_static("reSetBlattBirth", &EvtPDL::reSetBlattBirth, "i"_a, "blatt"_a)
        .def_static("includeBirthFactor", &EvtPDL::includeBirthFactor, "i"_a, "yesno"_a)
        .def_static("includeDecayFactor", &EvtPDL::includeDecayFactor, "i"_a, "yesno"_a)
        .def_static(
            "changeLS", [](EvtId i, std::string newLS) { EvtPDL::changeLS(i, newLS); },
            "i"_a, "newLS"_a)
        .def_static("setPWForDecay", &EvtPDL::setPWForDecay, "i"_a, "spin"_a, "d1"_a,
                    "d2"_a)
        .def_static("setPWForBirthL", &EvtPDL::setPWForBirthL, "i"_a, "spin"_a, "par"_a,
                    "othD"_a);

    nb::class_<EvtSpinDensity>(m, "EvtSpinDensity", "Spin density matrix.")
        .def(nb::init<>())
        .def(nb::init<const EvtSpinDensity&>(), "density"_a)
        .def("setDim", &EvtSpinDensity::setDim, "n"_a)
        .def("getDim", &EvtSpinDensity::getDim)
        .def("setDiag", &EvtSpinDensity::setDiag, "n"_a)
        .def("set", &EvtSpinDensity::set, "i"_a, "j"_a, "rhoij"_a)
        .def("get", &EvtSpinDensity::get, "i"_a, "j"_a)
        .def("normalizedProb", &EvtSpinDensity::normalizedProb, "d"_a)
        .def("check", &EvtSpinDensity::check,
             "Returns 1 if the matrix is Hermitian with a positive trace.")
        .def("__repr__", &pyevtgen::stream_str<EvtSpinDensity>);

    nb::class_<EvtParticle>(
        m, "EvtParticle",
        "Particle in an EvtGen decay tree.\n\n"
        "Create one with EvtParticleFactory.particleFactory(). Python owns the tree "
        "and deletes it once it no longer refers to any of its particles, so a "
        "particle remains valid as long as it is referenced. If EvtGen deletes "
        "daughters, for instance to decay a particle again, the daughters that "
        "Python still refers to are detached from the tree instead.",
        nb::is_weak_referenceable())
        .def("getId", &EvtParticle::getId)
        .def("setId", &EvtParticle::setId, "id"_a)
        .def("getName", &EvtParticle::getName)
        .def("getPDGId", &EvtParticle::getPDGId)
        .def("getSpinType", &EvtParticle::getSpinType)
        .def("getSpinStates", &EvtParticle::getSpinStates)
        .def("getP4", &EvtParticle::getP4,
             "Four-momentum in the rest frame of the parent.")
        .def("setP4", &EvtParticle::setP4, "p4"_a)
        .def("setP4WithFSR", &EvtParticle::setP4WithFSR, "p4"_a)
        .def("setFSRP4toZero", &EvtParticle::setFSRP4toZero)
        .def("getP4Lab", &EvtParticle::getP4Lab)
        .def("getP4LabBeforeFSR", &EvtParticle::getP4LabBeforeFSR)
        .def("getP4Restframe", &EvtParticle::getP4Restframe)
        .def("get4Pos", &EvtParticle::get4Pos,
             "Production four-position (ct, x, y, z) in mm in the lab frame.")
        .def("getLifetime", &EvtParticle::getLifetime,
             "Sampled proper decay time as c*t in mm.")
        .def("setLifetime", nb::overload_cast<double>(&EvtParticle::setLifetime), "tau"_a)
        .def("setLifetime", nb::overload_cast<>(&EvtParticle::setLifetime))
        .def("noLifeTime", &EvtParticle::noLifeTime)
        .def("mass", &EvtParticle::mass)
        .def("setMass", &EvtParticle::setMass, "m"_a)
        .def("getNDaug", &EvtParticle::getNDaug)
        .def(
            "getDaug",
            [](EvtParticle& self, int i) {
                if (i < 0 || static_cast<size_t>(i) >= self.getNDaug()) {
                    throw nb::index_error();
                }
                return wrap_particle(self.getDaug(i));
            },
            "i"_a, nb::sig("def getDaug(self, i: int) -> EvtParticle"))
        .def(
            "getParent",
            [](EvtParticle& self) { return wrap_particle(self.getParent()); },
            nb::sig("def getParent(self) -> EvtParticle | None"))
        .def(
            "nextIter",
            [](EvtParticle& self, EvtParticle* rootOfTree) {
                return wrap_particle(self.nextIter(rootOfTree));
            },
            "rootOfTree"_a.none() = nb::none(),
            nb::sig("def nextIter(self, rootOfTree: EvtParticle | None = None) -> "
                    "EvtParticle | None"),
            "Next particle of the tree in depth-first order, None at the end.")
        .def("getChannel", &EvtParticle::getChannel)
        .def("setChannel", &EvtParticle::setChannel, "i"_a)
        .def("isDecayed", &EvtParticle::isDecayed)
        .def("isInitialized", &EvtParticle::isInitialized)
        .def("hasValidP4", &EvtParticle::hasValidP4)
        .def(
            "decay",
            [](EvtParticle& self) {
                delete_daughters(&self, false);
                self.decay();
            },
            "Decay the particle and its daughters with the decay table. Decaying it "
            "again replaces its daughters.")
        .def(
            "deleteDaughters",
            [](EvtParticle& self, bool keepChannel) {
                delete_daughters(&self, keepChannel);
            },
            "keepChannel"_a = false,
            "Delete the daughters. Those that Python still refers to are detached "
            "instead.")
        .def(
            "makeDaughters",
            [](EvtParticle& self, const std::vector<EvtId>& idVector) {
                delete_daughters(&self, true);
                self.makeDaughters(static_cast<unsigned int>(idVector.size()), idVector);
            },
            "idVector"_a,
            "Create daughters with the given ids and uninitialized momenta.")
        .def(
            "initializePhaseSpace",
            [](EvtParticle& self, std::vector<EvtId> daughters, double poleSize,
               int whichTwo1, int whichTwo2) {
                delete_daughters(&self, true);
                return self.initializePhaseSpace(
                    static_cast<unsigned int>(daughters.size()), daughters.data(), false,
                    poleSize, whichTwo1, whichTwo2);
            },
            "daughters"_a, "poleSize"_a = -1.0, "whichTwo1"_a = 0, "whichTwo2"_a = 1,
            "Create daughters with the given ids and momenta from phase space. Returns "
            "the phase space weight.")
        .def("initDecay", &EvtParticle::initDecay, "useMinMass"_a = false)
        .def("generateMassTree", &EvtParticle::generateMassTree)
        .def("compMassProb", &EvtParticle::compMassProb)
        .def("setDecayProb", &EvtParticle::setDecayProb, "p"_a)
        .def("getDecayWeight", &EvtParticle::getDecayWeight, "tableIndex"_a = 0,
             "Weight of the selected decay channel in the decay table tableIndex.")
        .def("setDecayWeight", &EvtParticle::setDecayWeight, "decayWeight"_a,
             "tableIndex"_a = 0)
        .def("getDecayChainWeight",
             nb::overload_cast<const std::size_t>(&EvtParticle::getDecayChainWeight,
                                                  nb::const_),
             "tableIndex"_a,
             "Product of the decay weights of this particle and its descendants.")
        .def(
            "decayProb",
            [](EvtParticle& self) -> std::optional<double> {
                const double* prob = self.decayProb();
                return prob ? std::optional<double>(*prob) : std::nullopt;
            },
            "Probability that the decay model assigned, None if it is not set.")
        .def("firstornot", &EvtParticle::firstornot)
        .def("setFirstOrNot", &EvtParticle::setFirstOrNot)
        .def("resetFirstOrNot", &EvtParticle::resetFirstOrNot)
        .def("setDiagonalSpinDensity", &EvtParticle::setDiagonalSpinDensity)
        .def("setVectorSpinDensity", &EvtParticle::setVectorSpinDensity)
        .def("setSpinDensityForward", &EvtParticle::setSpinDensityForward, "rho"_a)
        .def("getSpinDensityForward", &EvtParticle::getSpinDensityForward)
        .def("setSpinDensityBackward", &EvtParticle::setSpinDensityBackward, "rho"_a)
        .def("getSpinDensityBackward", &EvtParticle::getSpinDensityBackward)
        .def("setSpinDensityForwardHelicityBasis",
             nb::overload_cast<const EvtSpinDensity&>(
                 &EvtParticle::setSpinDensityForwardHelicityBasis),
             "rho"_a)
        .def("setSpinDensityForwardHelicityBasis",
             nb::overload_cast<const EvtSpinDensity&, double, double, double>(
                 &EvtParticle::setSpinDensityForwardHelicityBasis),
             "rho"_a, "alpha"_a, "beta"_a, "gamma"_a)
        .def("rotateToHelicityBasis",
             nb::overload_cast<double, double, double>(
                 &EvtParticle::rotateToHelicityBasis, nb::const_),
             "alpha"_a, "beta"_a, "gamma"_a)
        .def("eps", &EvtParticle::eps, "i"_a,
             "Polarization vector in the rest frame of the particle. As in C++, this "
             "terminates the program if the particle has no polarization vectors.")
        .def("epsParent", &EvtParticle::epsParent, "i"_a)
        .def("epsPhoton", &EvtParticle::epsPhoton, "i"_a)
        .def("epsParentPhoton", &EvtParticle::epsParentPhoton, "i"_a)
        .def("sp", &EvtParticle::sp, "i"_a)
        .def("spParent", &EvtParticle::spParent, "i"_a)
        .def("spNeutrino", &EvtParticle::spNeutrino)
        .def("spParentNeutrino", &EvtParticle::spParentNeutrino)
        .def("epsTensor", &EvtParticle::epsTensor, "i"_a)
        .def("epsTensorParent", &EvtParticle::epsTensorParent, "i"_a)
        .def("spRS", &EvtParticle::spRS, "i"_a)
        .def("spRSParent", &EvtParticle::spRSParent, "i"_a)
        .def("getAttribute", &EvtParticle::getAttribute, "attName"_a)
        .def("setAttribute", &EvtParticle::setAttribute, "attName"_a, "attValue"_a)
        .def("getAttributeDouble", &EvtParticle::getAttributeDouble, "attName"_a)
        .def("setAttributeDouble", &EvtParticle::setAttributeDouble, "attName"_a,
             "attValue"_a)
        .def("treeStr", &EvtParticle::treeStr)
        .def("treeStrRec", &EvtParticle::treeStrRec, "level"_a)
        .def("printTree", &EvtParticle::printTree)
        .def("printTreeRec", &EvtParticle::printTreeRec, "level"_a)
        .def("printParticle", &EvtParticle::printParticle)
        .def("deleteTree", &delete_tree,
             "Kept for code that follows the C++ API: Python deletes the tree once it "
             "no longer refers to any of its particles.");

    nb::class_<EvtParticleFactory>(m, "EvtParticleFactory")
        .def_static(
            "particleFactory",
            [](EvtId id, const EvtVector4R& p4) {
                return particle_factory(id, p4, std::nullopt);
            },
            "id"_a, "p4"_a,
            nb::sig("def particleFactory(id: EvtId, p4: EvtVector4R) -> EvtParticle"),
            "Create a particle, the root of a new decay tree that Python owns.")
        .def_static(
            "particleFactory",
            [](EvtId id, const EvtVector4R& p4, const EvtSpinDensity& rho) {
                return particle_factory(id, p4, rho);
            },
            "id"_a, "p4"_a, "rho"_a,
            nb::sig("def particleFactory(id: EvtId, p4: EvtVector4R, rho: "
                    "EvtSpinDensity) -> EvtParticle"));

    nb::class_<EvtDecayBase>(m, "EvtDecayBase",
                             "Decay model of one decay channel. The models are owned by "
                             "the decay table.")
        .def("getName", &EvtDecayBase::getName)
        .def("getModelName", &EvtDecayBase::getModelName)
        .def("getParentId", &EvtDecayBase::getParentId)
        .def("getBranchingFraction", &EvtDecayBase::getBranchingFraction)
        .def("getNDaug", &EvtDecayBase::getNDaug)
        .def("getDaug", &EvtDecayBase::getDaug, "i"_a)
        .def("getDaugs",
             [](EvtDecayBase& self) {
                 const EvtId* daughters = self.getDaugs();
                 return std::vector<EvtId>(daughters, daughters + self.getNDaug());
             })
        .def("nRealDaughters", &EvtDecayBase::nRealDaughters)
        .def("getNArg", &EvtDecayBase::getNArg)
        .def("getArg", &EvtDecayBase::getArg, "j"_a)
        .def("getArgs",
             [](EvtDecayBase& self) {
                 const double* args = self.getArgs();
                 return std::vector<double>(args, args + self.getNArg());
             })
        .def("getArgStr", &EvtDecayBase::getArgStr, "j"_a)
        .def("getArgsStr",
             [](EvtDecayBase& self) {
                 const std::string* args = self.getArgsStr();
                 return std::vector<std::string>(args, args + self.getNArg());
             })
        .def("getStoredArg", &EvtDecayBase::getStoredArg, "j"_a)
        .def("getNStoredArg", &EvtDecayBase::getNStoredArg)
        .def("getDSum", &EvtDecayBase::getDSum)
        .def("getFSR", &EvtDecayBase::getFSR)
        .def("setFSR", &EvtDecayBase::setFSR)
        .def("getProbMax", &EvtDecayBase::getProbMax, "prob"_a)
        .def("resetProbMax", &EvtDecayBase::resetProbMax, "prob"_a)
        .def("setProbMax", &EvtDecayBase::setProbMax, "prbmx"_a)
        .def("noProbMax", &EvtDecayBase::noProbMax)
        .def("commandName", &EvtDecayBase::commandName)
        .def("command", &EvtDecayBase::command, "cmd"_a)
        .def("getParamName", &EvtDecayBase::getParamName, "i"_a)
        .def("getParamDefault", &EvtDecayBase::getParamDefault, "i"_a)
        .def("matchingDecay", &EvtDecayBase::matchingDecay, "other"_a)
        .def("summary", &EvtDecayBase::summary)
        .def("verbose", &EvtDecayBase::verbose)
        .def("setSummary", &EvtDecayBase::setSummary)
        .def("setVerbose", &EvtDecayBase::setVerbose)
        .def("printSummary", &EvtDecayBase::printSummary)
        .def("printInfo", &EvtDecayBase::printInfo)
        .def(
            "decay",
            [](EvtDecayBase& self, EvtParticle* p) {
                delete_daughters(p, true);
                self.decay(p);
            },
            "p"_a, "Decay the particle with this model only.")
        .def(
            "makeDecay",
            [](EvtDecayBase& self, EvtParticle* p, bool recursive) {
                delete_daughters(p, true);
                self.makeDecay(p, recursive);
            },
            "p"_a, "recursive"_a = true)
        .def_static("findMaxMass", &EvtDecayBase::findMaxMass, "p"_a)
        .def_static("findMass", &EvtDecayBase::findMass, "p"_a);

    nb::class_<EvtDecayTable>(m, "EvtDecayTable", "Decay tables that EvtGen has read.")
        .def_static("getInstance", &EvtDecayTable::getInstance, nb::rv_policy::reference)
        .def("getNDecayTables", &EvtDecayTable::getNDecayTables)
        .def("getNMode", &EvtDecayTable::getNMode, "ipar"_a, "tableIndex"_a = 0,
             "Number of decay channels of the particle with alias index ipar.")
        .def("getDecay", &EvtDecayTable::getDecay, "ipar"_a, "imode"_a,
             "tableIndex"_a = 0, nb::rv_policy::reference)
        .def("getDecayFunc", &EvtDecayTable::getDecayFunc, "particle"_a,
             "tableIndex"_a = 0, nb::rv_policy::reference,
             "Choose a decay channel for the particle and return its model.")
        .def("findDecayModel",
             nb::overload_cast<const EvtId, const std::size_t, const std::size_t>(
                 &EvtDecayTable::findDecayModel),
             "id"_a, "modeInt"_a, "tableIndex"_a = 0, nb::rv_policy::reference)
        .def("findDecayModel",
             nb::overload_cast<const std::size_t, const std::size_t, const std::size_t>(
                 &EvtDecayTable::findDecayModel),
             "aliasInt"_a, "modeInt"_a, "tableIndex"_a = 0, nb::rv_policy::reference)
        .def(
            "findChannel",
            [](const EvtDecayTable& self, EvtId parent, const std::string& model,
               const std::vector<EvtId>& daugs, const std::vector<std::string>& args,
               std::size_t tableIndex) {
                return self.findChannel(parent, model, daugs.size(), daugs.data(),
                                        args.size(), args.data(), tableIndex);
            },
            "parent"_a, "model"_a, "daugs"_a, "args"_a, "tableIndex"_a = 0)
        .def(
            "inChannelList",
            [](const EvtDecayTable& self, EvtId parent, const std::vector<EvtId>& daugs,
               std::size_t tableIndex) {
                return self.inChannelList(parent, daugs.size(), daugs.data(), tableIndex);
            },
            "parent"_a, "daugs"_a, "tableIndex"_a = 0)
        .def("getNModes",
             nb::overload_cast<const EvtId, const std::size_t>(&EvtDecayTable::getNModes,
                                                               nb::const_),
             "id"_a, "tableIndex"_a = 0)
        .def("getNModes",
             nb::overload_cast<const std::size_t, const std::size_t>(
                 &EvtDecayTable::getNModes, nb::const_),
             "aliasInt"_a, "tableIndex"_a = 0)
        .def("hasPythia",
             nb::overload_cast<const EvtId, const std::size_t>(&EvtDecayTable::hasPythia,
                                                               nb::const_),
             "id"_a, "tableIndex"_a = 0)
        .def("hasPythia",
             nb::overload_cast<const std::size_t, const std::size_t>(
                 &EvtDecayTable::hasPythia, nb::const_),
             "aliasInt"_a, "tableIndex"_a = 0)
        .def("readDecayFile", &EvtDecayTable::readDecayFile, "dec_name"_a,
             "verbose"_a = true, "tableIndex"_a = 0)
        .def("readXMLDecayFile", &EvtDecayTable::readXMLDecayFile, "dec_name"_a,
             "verbose"_a = true, "tableIndex"_a = 0)
        .def("readDecayFileArray", &EvtDecayTable::readDecayFileArray, "dec_names"_a,
             "verbose"_a = true, "Read one decay table from each file.")
        .def("readXMLDecayFileArray", &EvtDecayTable::readXMLDecayFileArray,
             "dec_names"_a, "verbose"_a = true)
        .def("checkParticle", &EvtDecayTable::checkParticle, "particle"_a)
        .def("printSummary", &EvtDecayTable::printSummary, "tableIndex"_a = 0)
        .def("stringToBoolean", &EvtDecayTable::stringToBoolean, "valStr"_a)
        .def("splitString", &EvtDecayTable::splitString, "theString"_a, "splitter"_a);

    nb::class_<EvtRandomEngine>(m, "EvtRandomEngine")
        .def("random", &EvtRandomEngine::random)
        .def("setSeed", &EvtRandomEngine::setSeed, "seed"_a)
        .def("lastSeed", &EvtRandomEngine::lastSeed);
    nb::class_<EvtMTRandomEngine, EvtRandomEngine>(m, "EvtMTRandomEngine",
                                                   "Mersenne Twister random engine.")
        .def(nb::init<unsigned long>(), "seed"_a = 1430957218);

    nb::class_<EvtRandom>(m, "EvtRandom")
        .def_static(
            "setRandomEngine",
            [](nb::object randomEngine) {
                // EvtRandom keeps a raw pointer, so keep the Python object alive
                install_engine(nb::cast<EvtRandomEngine*>(randomEngine));
                nb::module_::import_("pyevtgen._core").attr("_random_engine") =
                    randomEngine;
            },
            "randomEngine"_a)
        .def_static("random", &EvtRandom::random)
        .def_static("Flat", nb::overload_cast<>(&EvtRandom::Flat))
        .def_static("Flat", nb::overload_cast<double>(&EvtRandom::Flat), "max"_a)
        .def_static("Flat", nb::overload_cast<double, double>(&EvtRandom::Flat), "min"_a,
                    "max"_a)
        .def_static("Gaussian", &EvtRandom::Gaussian)
        .def_static("setSeed", &EvtRandom::setSeed, "seed"_a)
        .def_static("lastSeed", &EvtRandom::lastSeed);

    nb::class_<EvtGenKine>(m, "EvtGenKine")
        .def_static("PhaseSpace", &phase_space_kine, "mass"_a, "mp"_a,
                    "Generate one unweighted phase space decay. Returns the weight and "
                    "the daughter four-momenta, which C++ writes into its p4 argument.")
        .def_static(
            "PhaseSpacePole",
            [](double M, double m1, double m2, double m3, double a) {
                std::array<EvtVector4R, 10> p4;
                const double weight =
                    EvtGenKine::PhaseSpacePole(M, m1, m2, m3, a, p4.data());
                return std::make_tuple(
                    weight, std::vector<EvtVector4R>(p4.begin(), p4.begin() + 3));
            },
            "M"_a, "m1"_a, "m2"_a, "m3"_a, "a"_a,
            "Generate one three-body decay with a pole in the invariant mass of the "
            "first two daughters. Returns the weight and the daughter four-momenta.")
        .def_static("ThreeBodyKine", &EvtGenKine::ThreeBodyKine, "m12Sq"_a, "m23Sq"_a,
                    "p"_a,
                    "Set the momenta of the three daughters of p from two squared "
                    "invariant masses.");

    nb::class_<EvtAbsRadCorr>(m, "EvtAbsRadCorr", "Engine for final-state radiation.");

    nb::class_<EvtExternalGenList>(m, "EvtExternalGenList",
                                   "Decay models and FSR engines of external generators.")
        .def(nb::init<bool, std::string, std::string, bool>(),
             "convertPythiaCodes"_a = false, "pythiaXmlDir"_a = "",
             "photonType"_a = "gamma", "useEvtGenRandom"_a = true)
        .def(
            "getListOfModels",
            [](EvtExternalGenList& self) {
                const std::list<EvtDecayBase*> models = self.getListOfModels();
                return std::vector<EvtDecayBase*>(models.begin(), models.end());
            },
            nb::rv_policy::reference)
        .def("getVinciaQEDModel", &EvtExternalGenList::getVinciaQEDModel,
             "infraredCutOff"_a = 1.0e-7, nb::rv_policy::reference);

    nb::class_<EvtGen>(m, "EvtGen",
                       "The EvtGen generator. Only one instance can exist per process.")
        .def(
            "__init__",
            [](EvtGen* self, const std::vector<std::string>& decayNames,
               const std::string& pdtTableName, EvtRandomEngine* randomEngine,
               EvtAbsRadCorr* isrEngine, const std::vector<EvtDecayBase*>& extraModels,
               int mixingType) {
                if (decayNames.empty()) {
                    throw nb::value_error("At least one decay file is required");
                }
                claim_evtgen();
                if (randomEngine == nullptr) {
                    // The engine that EvtGen falls back to, but tracked here
                    static thread_local EvtSimpleRandomEngine defaultEngine;
                    randomEngine = &defaultEngine;
                }
                g_active_engine = randomEngine;
                const std::list<EvtDecayBase*> models = to_list(extraModels);
                new (self) EvtGen(decayNames, pdtTableName, randomEngine, isrEngine,
                                  &models, mixingType);
            },
            "decayNames"_a, "pdtTableName"_a, "randomEngine"_a = nb::none(),
            "isrEngine"_a = nb::none(), "extraModels"_a = std::vector<EvtDecayBase*>{},
            "mixingType"_a = 1, nb::keep_alive<1, 4>(), nb::keep_alive<1, 5>())
        .def("readUDecay", &EvtGen::readUDecay, "udecay_name"_a, "useXml"_a = false)
        .def(
            "generateDecay",
            [](EvtGen& self, EvtParticle* p) {
                delete_daughters(p, false);
                self.generateDecay(p);
            },
            "p"_a, "Decay the particle. Decaying it again replaces its daughters.");

    pyevtgen::bind_batch(m);

    m.def("phase_space", &phase_space, "parent_mass"_a, "masses"_a, "n"_a, "seed"_a,
          "Generate n unweighted phase space decays in the parent rest frame.");
}

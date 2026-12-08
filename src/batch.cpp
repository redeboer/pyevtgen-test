// Generation of many decays in C++, with the decay trees stored in flat arrays,
// because generating them one by one from Python is slow.
#include <nanobind/stl/optional.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "EvtGen/EvtGen.hh"
#include "EvtGenBase/EvtPDL.hh"
#include "EvtGenBase/EvtParticle.hh"
#include "EvtGenBase/EvtParticleFactory.hh"
#include "EvtGenBase/EvtSpinDensity.hh"
#include "common.hh"

using namespace nb::literals;

namespace pyevtgen {

namespace {

// NumPy array that takes over a vector, with an optional core dimension
template <typename T>
nb::object to_array(std::vector<T>&& values, size_t core = 0) {
    auto* data = new std::vector<T>(std::move(values));
    nb::capsule owner(data,
                      [](void* p) noexcept { delete static_cast<std::vector<T>*>(p); });
    const size_t rows = core > 0 ? data->size() / core : data->size();
    if (core > 0) {
        const size_t shape[2] = {rows, core};
        return nb::cast(nb::ndarray<nb::numpy, T>(data->data(), 2, shape, owner));
    }
    const size_t shape[1] = {rows};
    return nb::cast(nb::ndarray<nb::numpy, T>(data->data(), 1, shape, owner));
}

struct Particles {
    std::vector<int64_t> event_offsets{0};
    std::vector<int64_t> parent;
    std::vector<int64_t> first_daughter;
    std::vector<int64_t> n_daughters;
    std::vector<int64_t> pdg;
    std::vector<int64_t> id;
    std::vector<int64_t> alias;
    std::vector<int64_t> channel;
    std::vector<double> p4;
    std::vector<double> x4;
    std::vector<double> lifetime;

    // Append a decay tree in breadth-first order, so that the daughters of each
    // particle are consecutive
    void append(EvtParticle* root) {
        std::vector<EvtParticle*> queue{root};
        const auto offset = static_cast<int64_t>(pdg.size());
        parent.push_back(-1);
        for (size_t k = 0; k < queue.size(); ++k) {
            EvtParticle* p = queue[k];
            const auto n = static_cast<int64_t>(p->getNDaug());
            first_daughter.push_back(n > 0 ? offset + static_cast<int64_t>(queue.size())
                                           : -1);
            n_daughters.push_back(n);
            for (int64_t i = 0; i < n; ++i) {
                queue.push_back(p->getDaug(static_cast<int>(i)));
                parent.push_back(offset + static_cast<int64_t>(k));
            }
            pdg.push_back(p->getPDGId());
            id.push_back(p->getId().getId());
            alias.push_back(p->getId().getAlias());
            channel.push_back(p->getChannel());
            const EvtVector4R momentum = p->getP4Lab();
            const EvtVector4R position = p->get4Pos();
            for (int i = 0; i < 4; ++i) {
                p4.push_back(momentum.get(i));
                x4.push_back(position.get(i));
            }
            lifetime.push_back(p->getLifetime());
        }
        event_offsets.push_back(static_cast<int64_t>(pdg.size()));
    }

    nb::dict to_dict() && {
        nb::dict arrays;
        arrays["event_offsets"] = to_array(std::move(event_offsets));
        arrays["parent"] = to_array(std::move(parent));
        arrays["first_daughter"] = to_array(std::move(first_daughter));
        arrays["n_daughters"] = to_array(std::move(n_daughters));
        arrays["pdg"] = to_array(std::move(pdg));
        arrays["id"] = to_array(std::move(id));
        arrays["alias"] = to_array(std::move(alias));
        arrays["channel"] = to_array(std::move(channel));
        arrays["p4"] = to_array(std::move(p4), 4);
        arrays["x4"] = to_array(std::move(x4), 4);
        arrays["lifetime"] = to_array(std::move(lifetime));
        return arrays;
    }
};

nb::dict generate_decays(EvtGen& evtgen, EvtId parent, size_t n,
                         std::optional<EvtVector4R> p4,
                         std::optional<EvtSpinDensity> rho) {
    const EvtVector4R momentum =
        p4.value_or(EvtVector4R(EvtPDL::getMeanMass(parent), 0.0, 0.0, 0.0));
    Particles particles;
    for (size_t i = 0; i < n; ++i) {
        EvtParticle* root = EvtParticleFactory::particleFactory(parent, momentum);
        if (rho) {
            root->setSpinDensityForward(*rho);
        } else {
            root->setDiagonalSpinDensity();
        }
        evtgen.generateDecay(root);
        particles.append(root);
        root->deleteTree();
    }
    return std::move(particles).to_dict();
}

}  // namespace

void bind_batch(nb::module_& m) {
    m.def("generate_decays", &generate_decays, "evtgen"_a, "parent"_a, "n"_a,
          "p4"_a.none() = nb::none(), "rho"_a.none() = nb::none(),
          "Generate n decays and return their particles as flat arrays.");
}

}  // namespace pyevtgen

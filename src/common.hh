// Declarations shared by the source files of the bindings.
#pragma once

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/complex.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

#include <complex>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "EvtGenBase/EvtComplex.hh"
#include "EvtGenBase/EvtId.hh"
#include "EvtGenBase/EvtVector4R.hh"

namespace nb = nanobind;

// EvtComplex is passed to and from Python as a built-in complex number
namespace nanobind::detail {
template <>
struct type_caster<EvtComplex> {
    NB_TYPE_CASTER(EvtComplex, const_name("complex"))

    bool from_python(handle src, uint8_t flags, cleanup_list* cleanup) noexcept {
        make_caster<std::complex<double>> caster;
        if (!caster.from_python(src, flags, cleanup)) {
            return false;
        }
        const std::complex<double> z = caster.value;
        value = EvtComplex(z.real(), z.imag());
        return true;
    }

    static handle from_cpp(const EvtComplex& z, rv_policy p, cleanup_list* c) noexcept {
        const std::complex<double> value(real(z), imag(z));
        return make_caster<std::complex<double>>::from_cpp(value, p, c);
    }
};
}  // namespace nanobind::detail

namespace pyevtgen {

// Text of operator<< of an EvtGen type
template <typename T>
std::string stream_str(const T& value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

// Arguments of an array overload, broadcast against each other like NumPy does.
// Each argument has a core dimension, 4 for four-vectors and 0 for scalars, that
// is not broadcast.
class Broadcast {
  public:
    Broadcast(std::initializer_list<std::pair<nb::handle, size_t>> args,
              const char* dtype = "float64");
    size_t size() const { return m_size; }
    const void* data(size_t i) const { return m_data[i]; }
    template <typename T>
    const T* get(size_t i) const {
        return static_cast<const T*>(m_data[i]);
    }
    // New C-contiguous array with the broadcast shape and a core dimension
    nb::object empty(size_t core, const char* dtype = "float64") const;
    static void* mutable_data(nb::handle array);

  private:
    std::vector<nb::object> m_arrays;
    std::vector<const void*> m_data;
    nb::tuple m_shape;
    size_t m_size = 1;
};

template <typename F, size_t... I>
nb::object map_vectors_impl(F f, const Broadcast& b, std::index_sequence<I...>) {
    using Result =
        std::invoke_result_t<F, decltype(static_cast<void>(I), EvtVector4R())...>;
    constexpr bool is_vector = std::is_same_v<Result, EvtVector4R>;
    nb::object out = b.empty(is_vector ? 4 : 0);
    auto* o = static_cast<double*>(Broadcast::mutable_data(out));
    const auto vector_at = [&b](size_t arg, size_t i) {
        const double* x = b.get<double>(arg) + 4 * i;
        return EvtVector4R(x[0], x[1], x[2], x[3]);
    };
    for (size_t i = 0; i < b.size(); ++i) {
        const Result result = std::invoke(f, vector_at(I, i)...);
        if constexpr (is_vector) {
            for (int k = 0; k < 4; ++k) {
                o[4 * i + k] = result.get(k);
            }
        } else {
            o[i] = result;
        }
    }
    return out;
}

// Apply f, a function or method of EvtVector4R, to arrays of four-vectors with shape
// (..., 4) that broadcast against each other. Returns an array of the results, with a
// core dimension of 4 if f returns a four-vector.
template <typename F, typename... Handles>
nb::object map_vectors(F f, Handles... vectors) {
    const Broadcast b({std::pair<nb::handle, size_t>{vectors, 4}...});
    return map_vectors_impl(f, b, std::index_sequence_for<Handles...>{});
}

// Apply f(EvtId) to an integer array of particle indices, as returned by
// EvtId.getId(), into an array of the given NumPy type
template <typename F>
nb::object map_ids(F f, nb::handle ids, const char* out_dtype) {
    const Broadcast b({{ids, 0}}, "int64");
    nb::object out = b.empty(0, out_dtype);
    void* o = Broadcast::mutable_data(out);
    const auto* x = b.get<int64_t>(0);
    for (size_t i = 0; i < b.size(); ++i) {
        const int id = static_cast<int>(x[i]);
        const auto result = f(EvtId(id, id));
        using Result = std::decay_t<decltype(result)>;
        if constexpr (std::is_same_v<Result, EvtId>) {
            static_cast<int64_t*>(o)[i] = result.getId();
        } else if constexpr (std::is_floating_point_v<Result>) {
            static_cast<double*>(o)[i] = result;
        } else {
            static_cast<int64_t*>(o)[i] = static_cast<int64_t>(result);
        }
    }
    return out;
}

void bind_vectors(nb::module_& m);
void bind_batch(nb::module_& m);

}  // namespace pyevtgen

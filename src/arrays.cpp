// cspell:ignore asarray ascontiguousarray ndim
// Broadcasting of the arguments of array overloads, which NumPy does for us.
#include <cstdint>

#include "common.hh"

using namespace nb::literals;

namespace pyevtgen {

namespace {

const void* data_pointer(nb::handle array) {
    return reinterpret_cast<const void*>(
        nb::cast<uintptr_t>(array.attr("__array_interface__")["data"][0]));
}

}  // namespace

Broadcast::Broadcast(std::initializer_list<std::pair<nb::handle, size_t>> args,
                     const char* dtype) {
    const nb::module_ np = nb::module_::import_("numpy");
    std::vector<nb::object> arrays;
    nb::list shapes;
    for (const auto& [arg, core] : args) {
        nb::object array = np.attr("asarray")(arg, "dtype"_a = dtype);
        nb::tuple shape = array.attr("shape");
        if (core > 0) {
            const size_t ndim = nb::len(shape);
            if (ndim == 0 || nb::cast<size_t>(shape[ndim - 1]) != core) {
                throw nb::value_error(
                    ("Expected an array with a last dimension of " + std::to_string(core))
                        .c_str());
            }
            nb::list leading;
            for (size_t k = 0; k + 1 < ndim; ++k) {
                leading.append(shape[k]);
            }
            shape = nb::tuple(leading);
        }
        shapes.append(shape);
        arrays.push_back(array);
    }
    m_shape = nb::tuple(np.attr("broadcast_shapes")(*shapes));
    for (const nb::handle size : m_shape) {
        m_size *= nb::cast<size_t>(size);
    }
    size_t i = 0;
    for (const auto& [arg, core] : args) {
        nb::object target = m_shape;
        if (core > 0) {
            target = m_shape + nb::make_tuple(core);
        }
        nb::object array =
            np.attr("ascontiguousarray")(np.attr("broadcast_to")(arrays[i++], target));
        m_data.push_back(data_pointer(array));
        m_arrays.push_back(std::move(array));
    }
}

nb::object Broadcast::empty(size_t core, const char* dtype) const {
    nb::object shape = m_shape;
    if (core > 0) {
        shape = m_shape + nb::make_tuple(core);
    }
    return nb::module_::import_("numpy").attr("empty")(shape, "dtype"_a = dtype);
}

void* Broadcast::mutable_data(nb::handle array) {
    return const_cast<void*>(data_pointer(array));
}

}  // namespace pyevtgen

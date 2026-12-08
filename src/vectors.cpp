// cspell:ignore rmul
// Bindings of the vectors, tensors and spinors of EvtGen and the free functions
// that act on them. Methods of EvtVector4R and the free functions boostTo() and
// rotateEuler() also accept arrays of four-vectors, see map_vectors().
#include <nanobind/operators.h>

#include "EvtGenBase/EvtDiracSpinor.hh"
#include "EvtGenBase/EvtRaritaSchwinger.hh"
#include "EvtGenBase/EvtTensor3C.hh"
#include "EvtGenBase/EvtTensor4C.hh"
#include "EvtGenBase/EvtVector3C.hh"
#include "EvtGenBase/EvtVector3R.hh"
#include "EvtGenBase/EvtVector4C.hh"
#include "EvtGenBase/EvtVector4R.hh"
#include "common.hh"

using namespace nb::literals;

// Types of the array overloads in their signatures
#define ARRAY "numpy.typing.ArrayLike"
#define FLOATS "numpy.typing.NDArray[numpy.float64]"

namespace pyevtgen {

namespace {

// Python's sequence protocol for a vector with n components, read with get(i)
template <typename T, typename Get>
void add_sequence_protocol(nb::class_<T>& cls, int n, Get get) {
    cls.def("__len__", [n](const T&) { return n; })
        .def("__getitem__",
             [n, get](const T& self, int i) {
                 if (i < 0) {
                     i += n;
                 }
                 if (i < 0 || i >= n) {
                     throw nb::index_error();
                 }
                 return get(self, i);
             })
        .def("__iter__", [n, get](const T& self) {
            nb::list items;
            for (int i = 0; i < n; ++i) {
                items.append(get(self, i));
            }
            return nb::iter(items);
        });
}

template <typename T>
void add_repr(nb::class_<T>& cls) {
    cls.def("__repr__", [](const T& self) { return stream_str(self); });
}

nb::object rotate_vectors(nb::handle rs, nb::handle alpha, nb::handle beta,
                          nb::handle gamma) {
    const Broadcast b({{rs, 4}, {alpha, 0}, {beta, 0}, {gamma, 0}});
    nb::object out = b.empty(4);
    auto* o = static_cast<double*>(Broadcast::mutable_data(out));
    const double* p = b.get<double>(0);
    for (size_t i = 0; i < b.size(); ++i) {
        const EvtVector4R v(p[4 * i], p[4 * i + 1], p[4 * i + 2], p[4 * i + 3]);
        const EvtVector4R r =
            rotateEuler(v, b.get<double>(1)[i], b.get<double>(2)[i], b.get<double>(3)[i]);
        for (int k = 0; k < 4; ++k) {
            o[4 * i + k] = r.get(k);
        }
    }
    return out;
}

void bind_real_vectors(nb::module_& m) {
    nb::class_<EvtVector3R> vector3r(m, "EvtVector3R", "Three-vector of real numbers.");
    vector3r.def(nb::init<>())
        .def(nb::init<double, double, double>(), "x"_a, "y"_a, "z"_a)
        .def("get", &EvtVector3R::get, "i"_a)
        .def("set", nb::overload_cast<int, double>(&EvtVector3R::set), "i"_a, "d"_a)
        .def("set", nb::overload_cast<double, double, double>(&EvtVector3R::set), "x"_a,
             "y"_a, "z"_a)
        .def("applyRotateEuler", &EvtVector3R::applyRotateEuler, "phi"_a, "theta"_a,
             "ksi"_a)
        .def("dot", &EvtVector3R::dot, "v2"_a)
        .def("d3mag", &EvtVector3R::d3mag)
        .def(nb::self + nb::self)
        .def(nb::self - nb::self)
        .def(nb::self * double())
        .def(double() * nb::self)
        .def(nb::self / double())
        .def(nb::self += nb::self, nb::rv_policy::none)
        .def(nb::self -= nb::self, nb::rv_policy::none)
        .def(nb::self *= double(), nb::rv_policy::none)
        .def(nb::self /= double(), nb::rv_policy::none)
        .def(
            "__mul__", [](const EvtVector3R& a, const EvtVector3R& b) { return a * b; },
            nb::is_operator(), "Scalar product, as operator* in C++.");
    add_sequence_protocol(vector3r, 3,
                          [](const EvtVector3R& v, int i) { return v.get(i); });
    add_repr(vector3r);

    nb::class_<EvtVector4R> vector4r(
        m, "EvtVector4R",
        "Four-vector (E, px, py, pz) in GeV.\n\n"
        "The methods that return a number or a four-vector can also be called on the "
        "class with arrays of shape (..., 4), which broadcast like NumPy arrays: "
        "EvtVector4R.mass(p4) returns the masses of an array of four-momenta.");
    vector4r.def(nb::init<>())
        .def(nb::init<double, double, double, double>(), "e"_a, "px"_a, "py"_a, "pz"_a)
        .def("get", &EvtVector4R::get, "i"_a)
        .def("set", nb::overload_cast<int, double>(&EvtVector4R::set), "i"_a, "d"_a)
        .def("set", nb::overload_cast<double, double, double, double>(&EvtVector4R::set),
             "e"_a, "px"_a, "py"_a, "pz"_a)
        .def("mass", &EvtVector4R::mass)
        .def(
            "mass", [](nb::handle p) { return map_vectors(&EvtVector4R::mass, p); },
            nb::sig("def mass(self: " ARRAY ") -> " FLOATS))
        .def("mass2", &EvtVector4R::mass2)
        .def(
            "mass2", [](nb::handle p) { return map_vectors(&EvtVector4R::mass2, p); },
            nb::sig("def mass2(self: " ARRAY ") -> " FLOATS))
        .def("d3mag", &EvtVector4R::d3mag)
        .def(
            "d3mag", [](nb::handle p) { return map_vectors(&EvtVector4R::d3mag, p); },
            nb::sig("def d3mag(self: " ARRAY ") -> " FLOATS))
        .def("dot", &EvtVector4R::dot, "v2"_a,
             "Scalar product of the spatial components.")
        .def(
            "dot",
            [](nb::handle p, nb::handle v2) {
                return map_vectors(&EvtVector4R::dot, p, v2);
            },
            "v2"_a, nb::sig("def dot(self: " ARRAY ", v2: " ARRAY ") -> " FLOATS))
        .def("cont", &EvtVector4R::cont, "v4"_a, "Minkowski scalar product.")
        .def(
            "cont",
            [](nb::handle p, nb::handle v4) {
                return map_vectors(&EvtVector4R::cont, p, v4);
            },
            "v4"_a, nb::sig("def cont(self: " ARRAY ", v4: " ARRAY ") -> " FLOATS))
        .def("cross", &EvtVector4R::cross, "v2"_a,
             "Cross product of the spatial components, with zero energy.")
        .def(
            "cross",
            [](nb::handle p, nb::handle v2) {
                return map_vectors(
                    [](EvtVector4R a, const EvtVector4R& b) { return a.cross(b); }, p,
                    v2);
            },
            "v2"_a, nb::sig("def cross(self: " ARRAY ", v2: " ARRAY ") -> " FLOATS))
        .def("dotr3", &EvtVector4R::dotr3, "p1"_a, "p2"_a)
        .def(
            "dotr3",
            [](nb::handle p, nb::handle p1, nb::handle p2) {
                return map_vectors(&EvtVector4R::dotr3, p, p1, p2);
            },
            "p1"_a, "p2"_a,
            nb::sig("def dotr3(self: " ARRAY ", p1: " ARRAY ", p2: " ARRAY
                    ") -> " FLOATS))
        .def("mag2r3", &EvtVector4R::mag2r3, "p1"_a)
        .def(
            "mag2r3",
            [](nb::handle p, nb::handle p1) {
                return map_vectors(&EvtVector4R::mag2r3, p, p1);
            },
            "p1"_a, nb::sig("def mag2r3(self: " ARRAY ", p1: " ARRAY ") -> " FLOATS))
        .def("magr3", &EvtVector4R::magr3, "p1"_a)
        .def(
            "magr3",
            [](nb::handle p, nb::handle p1) {
                return map_vectors(&EvtVector4R::magr3, p, p1);
            },
            "p1"_a, nb::sig("def magr3(self: " ARRAY ", p1: " ARRAY ") -> " FLOATS))
        .def("scalartripler3", &EvtVector4R::scalartripler3, "p1"_a, "p2"_a, "p3"_a)
        .def(
            "scalartripler3",
            [](nb::handle p, nb::handle p1, nb::handle p2, nb::handle p3) {
                return map_vectors(&EvtVector4R::scalartripler3, p, p1, p2, p3);
            },
            "p1"_a, "p2"_a, "p3"_a,
            nb::sig("def scalartripler3(self: " ARRAY ", p1: " ARRAY ", p2: " ARRAY
                    ", p3: " ARRAY ") -> " FLOATS))
        .def("applyRotateEuler", &EvtVector4R::applyRotateEuler, "alpha"_a, "beta"_a,
             "gamma"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector4R&, bool>(&EvtVector4R::applyBoostTo),
             "p4"_a, "inverse"_a = false)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector3R&, bool>(&EvtVector4R::applyBoostTo),
             "boost"_a, "inverse"_a = false)
        .def(nb::self + nb::self)
        .def(nb::self - nb::self)
        .def(nb::self * double())
        .def(double() * nb::self)
        .def(nb::self / double())
        .def(nb::self += nb::self, nb::rv_policy::none)
        .def(nb::self -= nb::self, nb::rv_policy::none)
        .def(nb::self *= double(), nb::rv_policy::none)
        .def(nb::self /= double(), nb::rv_policy::none)
        .def(
            "__mul__", [](const EvtVector4R& a, const EvtVector4R& b) { return a * b; },
            nb::is_operator(), "Minkowski scalar product, as operator* in C++.");
    add_sequence_protocol(vector4r, 4,
                          [](const EvtVector4R& v, int i) { return v.get(i); });
    add_repr(vector4r);

    m.def(
        "cross",
        [](const EvtVector3R& v1, const EvtVector3R& v2) { return cross(v1, v2); },
        "v1"_a, "v2"_a);
}

void bind_complex_vectors(nb::module_& m) {
    nb::class_<EvtVector3C> vector3c(m, "EvtVector3C",
                                     "Three-vector of complex numbers.");
    vector3c.def(nb::init<>())
        .def(nb::init<const EvtComplex&, const EvtComplex&, const EvtComplex&>(), "x"_a,
             "y"_a, "z"_a)
        .def(nb::init<const EvtVector3R&>(), "v1"_a)
        .def("get", &EvtVector3C::get, "i"_a)
        .def("set", nb::overload_cast<const int, const EvtComplex&>(&EvtVector3C::set),
             "i"_a, "c"_a)
        .def("set",
             nb::overload_cast<const EvtComplex&, const EvtComplex&, const EvtComplex&>(
                 &EvtVector3C::set),
             "x"_a, "y"_a, "z"_a)
        .def("applyRotateEuler", &EvtVector3C::applyRotateEuler, "phi"_a, "theta"_a,
             "ksi"_a)
        .def("conj", &EvtVector3C::conj)
        .def("cross", &EvtVector3C::cross, "v2"_a)
        .def(nb::self + nb::self)
        .def(nb::self - nb::self)
        .def(nb::self * EvtComplex())
        .def(EvtComplex() * nb::self)
        .def(nb::self += nb::self, nb::rv_policy::none)
        .def(nb::self -= nb::self, nb::rv_policy::none)
        .def(nb::self *= EvtComplex(), nb::rv_policy::none)
        .def(nb::self /= EvtComplex(), nb::rv_policy::none)
        .def(
            "__mul__", [](const EvtVector3C& a, const EvtVector3C& b) { return a * b; },
            nb::is_operator())
        .def(
            "__mul__", [](const EvtVector3C& a, const EvtVector3R& b) { return a * b; },
            nb::is_operator())
        .def(
            "__rmul__", [](const EvtVector3C& a, const EvtVector3R& b) { return b * a; },
            nb::is_operator());
    add_sequence_protocol(vector3c, 3,
                          [](const EvtVector3C& v, int i) { return v.get(i); });
    add_repr(vector3c);

    nb::class_<EvtVector4C> vector4c(
        m, "EvtVector4C",
        "Four-vector of complex numbers, like a polarization "
        "vector.");
    vector4c.def(nb::init<>())
        .def(nb::init<const EvtComplex&, const EvtComplex&, const EvtComplex&,
                      const EvtComplex&>(),
             "e"_a, "px"_a, "py"_a, "pz"_a)
        .def(nb::init<const EvtVector4R&>(), "v1"_a)
        .def("get", &EvtVector4C::get, "i"_a)
        .def("set", nb::overload_cast<int, const EvtComplex&>(&EvtVector4C::set), "i"_a,
             "c"_a)
        .def("set",
             nb::overload_cast<const EvtComplex&, const EvtComplex&, const EvtComplex&,
                               const EvtComplex&>(&EvtVector4C::set),
             "e"_a, "px"_a, "py"_a, "pz"_a)
        .def("cont", &EvtVector4C::cont, "v4"_a)
        .def("conj", &EvtVector4C::conj)
        .def("vec", &EvtVector4C::vec, "Spatial components.")
        .def("applyRotateEuler", &EvtVector4C::applyRotateEuler, "alpha"_a, "beta"_a,
             "gamma"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector4R&>(&EvtVector4C::applyBoostTo), "p4"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector3R&>(&EvtVector4C::applyBoostTo), "boost"_a)
        .def(nb::self + nb::self)
        .def(nb::self - nb::self)
        .def(nb::self * EvtComplex())
        .def(EvtComplex() * nb::self)
        .def(double() * nb::self)
        .def(nb::self += nb::self, nb::rv_policy::none)
        .def(nb::self -= nb::self, nb::rv_policy::none)
        .def(nb::self *= EvtComplex(), nb::rv_policy::none)
        .def(
            "__mul__", [](const EvtVector4C& a, const EvtVector4C& b) { return a * b; },
            nb::is_operator(), "Minkowski scalar product, as operator* in C++.")
        .def(
            "__mul__", [](const EvtVector4C& a, const EvtVector4R& b) { return a * b; },
            nb::is_operator())
        .def(
            "__rmul__", [](const EvtVector4C& a, const EvtVector4R& b) { return b * a; },
            nb::is_operator());
    add_sequence_protocol(vector4c, 4,
                          [](const EvtVector4C& v, int i) { return v.get(i); });
    add_repr(vector4c);
}

void bind_tensors(nb::module_& m) {
    nb::class_<EvtTensor3C> tensor3c(m, "EvtTensor3C", "Complex rank-2 tensor in 3D.");
    tensor3c.def(nb::init<>())
        .def(nb::init<double, double, double>(), "d11"_a, "d22"_a, "d33"_a)
        .def("get", &EvtTensor3C::get, "i"_a, "j"_a)
        .def("set", &EvtTensor3C::set, "i"_a, "j"_a, "c"_a)
        .def("trace", &EvtTensor3C::trace)
        .def_static("id", &EvtTensor3C::id, "Identity tensor.")
        .def("zero", &EvtTensor3C::zero)
        .def("applyRotateEuler", &EvtTensor3C::applyRotateEuler, "phi"_a, "theta"_a,
             "ksi"_a)
        .def("conj", nb::overload_cast<>(&EvtTensor3C::conj, nb::const_))
        .def("cont1",
             nb::overload_cast<const EvtVector3C&>(&EvtTensor3C::cont1, nb::const_),
             "v"_a)
        .def("cont1",
             nb::overload_cast<const EvtVector3R&>(&EvtTensor3C::cont1, nb::const_),
             "v"_a)
        .def("cont2",
             nb::overload_cast<const EvtVector3C&>(&EvtTensor3C::cont2, nb::const_),
             "v"_a)
        .def("cont2",
             nb::overload_cast<const EvtVector3R&>(&EvtTensor3C::cont2, nb::const_),
             "v"_a)
        .def(nb::self + nb::self)
        .def(nb::self - nb::self)
        .def(nb::self * EvtComplex())
        .def(EvtComplex() * nb::self)
        .def(nb::self * double())
        .def(double() * nb::self);
    add_repr(tensor3c);

    nb::class_<EvtTensor4C> tensor4c(m, "EvtTensor4C", "Complex rank-2 Lorentz tensor.");
    tensor4c.def(nb::init<>())
        .def(nb::init<double, double, double, double>(), "t00"_a, "t11"_a, "t22"_a,
             "t33"_a)
        .def("get", &EvtTensor4C::get, "i"_a, "j"_a)
        .def("set", &EvtTensor4C::set, "i"_a, "j"_a, "c"_a)
        .def("setdiag", &EvtTensor4C::setdiag, "t00"_a, "t11"_a, "t22"_a, "t33"_a)
        .def("trace", &EvtTensor4C::trace)
        .def_static("g", &EvtTensor4C::g, "Metric tensor.")
        .def("zero", &EvtTensor4C::zero)
        .def("addDirProd", &EvtTensor4C::addDirProd, "p1"_a, "p2"_a, nb::rv_policy::none)
        .def("applyRotateEuler", &EvtTensor4C::applyRotateEuler, "alpha"_a, "beta"_a,
             "gamma"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector4R&>(&EvtTensor4C::applyBoostTo), "p4"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector3R&>(&EvtTensor4C::applyBoostTo), "boost"_a)
        .def("conj", nb::overload_cast<>(&EvtTensor4C::conj, nb::const_))
        .def("cont1",
             nb::overload_cast<const EvtVector4C&>(&EvtTensor4C::cont1, nb::const_),
             "v4"_a)
        .def("cont1",
             nb::overload_cast<const EvtVector4R&>(&EvtTensor4C::cont1, nb::const_),
             "v4"_a)
        .def("cont2",
             nb::overload_cast<const EvtVector4C&>(&EvtTensor4C::cont2, nb::const_),
             "v4"_a)
        .def("cont2",
             nb::overload_cast<const EvtVector4R&>(&EvtTensor4C::cont2, nb::const_),
             "v4"_a)
        .def(nb::self + nb::self)
        .def(nb::self - nb::self)
        .def(nb::self * EvtComplex())
        .def(EvtComplex() * nb::self)
        .def(nb::self * double())
        .def(double() * nb::self)
        .def(nb::self += nb::self, nb::rv_policy::none)
        .def(nb::self -= nb::self, nb::rv_policy::none);
    add_repr(tensor4c);

    m.def(
        "directProd",
        [](const EvtVector4R& c1, const EvtVector4R& c2) {
            return EvtGenFunctions::directProd(c1, c2);
        },
        "c1"_a, "c2"_a);
    m.def(
        "directProd",
        [](const EvtVector4C& c1, const EvtVector4C& c2) {
            return EvtGenFunctions::directProd(c1, c2);
        },
        "c1"_a, "c2"_a);
    m.def(
        "directProd",
        [](const EvtVector4C& c1, const EvtVector4R& c2) {
            return EvtGenFunctions::directProd(c1, c2);
        },
        "c1"_a, "c2"_a);
    m.def(
        "directProd",
        [](const EvtVector3C& c1, const EvtVector3C& c2) {
            return EvtGenFunctions::directProd(c1, c2);
        },
        "c1"_a, "c2"_a);
    m.def(
        "directProd",
        [](const EvtVector3C& c1, const EvtVector3R& c2) {
            return EvtGenFunctions::directProd(c1, c2);
        },
        "c1"_a, "c2"_a);
    m.def(
        "directProd",
        [](const EvtVector3R& c1, const EvtVector3R& c2) {
            return EvtGenFunctions::directProd(c1, c2);
        },
        "c1"_a, "c2"_a);
    m.def("dual", [](const EvtTensor4C& t2) { return dual(t2); }, "t2"_a);
    m.def("conj", [](const EvtTensor4C& t2) { return conj(t2); }, "t2"_a);
    m.def("conj", [](const EvtTensor3C& t2) { return conj(t2); }, "t2"_a);
    m.def(
        "cont22",
        [](const EvtTensor4C& t1, const EvtTensor4C& t2) { return cont22(t1, t2); },
        "t1"_a, "t2"_a);
    m.def(
        "cont22",
        [](const EvtTensor3C& t1, const EvtTensor3C& t2) { return cont22(t1, t2); },
        "t1"_a, "t2"_a);
    m.def(
        "cont11",
        [](const EvtTensor4C& t1, const EvtTensor4C& t2) { return cont11(t1, t2); },
        "t1"_a, "t2"_a);
    m.def(
        "cont11",
        [](const EvtTensor3C& t1, const EvtTensor3C& t2) { return cont11(t1, t2); },
        "t1"_a, "t2"_a);
    m.def(
        "cont", [](const EvtTensor4C& t1, const EvtTensor4C& t2) { return cont(t1, t2); },
        "t1"_a, "t2"_a);
    m.def(
        "eps", [](const EvtVector3R& v) { return EvtGenFunctions::eps(v); }, "v"_a,
        "Totally antisymmetric tensor contracted with a vector.");
}

void bind_spinors(nb::module_& m) {
    nb::class_<EvtDiracSpinor> dirac(m, "EvtDiracSpinor", "Dirac spinor.");
    dirac.def(nb::init<>())
        .def(nb::init<const EvtComplex&, const EvtComplex&, const EvtComplex&,
                      const EvtComplex&>(),
             "sp0"_a, "sp1"_a, "sp2"_a, "sp3"_a)
        .def("set", &EvtDiracSpinor::set, "sp0"_a, "sp1"_a, "sp2"_a, "sp3"_a)
        .def("set_spinor", &EvtDiracSpinor::set_spinor, "i"_a, "sp"_a)
        .def("get_spinor", &EvtDiracSpinor::get_spinor, "i"_a)
        .def("conj", &EvtDiracSpinor::conj)
        .def("adjoint", &EvtDiracSpinor::adjoint)
        .def("applyRotateEuler", &EvtDiracSpinor::applyRotateEuler, "alpha"_a, "beta"_a,
             "gamma"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector4R&>(&EvtDiracSpinor::applyBoostTo), "p4"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector3R&>(&EvtDiracSpinor::applyBoostTo),
             "boost"_a)
        .def(nb::self + nb::self)
        .def(nb::self - nb::self)
        .def(EvtComplex() * nb::self)
        .def(nb::self += nb::self, nb::rv_policy::none)
        .def(nb::self -= nb::self, nb::rv_policy::none)
        .def(
            "__mul__",
            [](const EvtDiracSpinor& d, const EvtDiracSpinor& dp) { return d * dp; },
            nb::is_operator(), "Product of the adjoint of this spinor with another.");
    add_sequence_protocol(dirac, 4,
                          [](const EvtDiracSpinor& s, int i) { return s.get_spinor(i); });
    add_repr(dirac);

    nb::class_<EvtRaritaSchwinger> rarita(
        m, "EvtRaritaSchwinger", "Rarita-Schwinger spinor of a spin-3/2 particle.");
    rarita.def(nb::init<>())
        .def("set", &EvtRaritaSchwinger::set, "i"_a, "j"_a, "sp"_a)
        .def("get", &EvtRaritaSchwinger::get, "i"_a, "j"_a)
        .def("getVector", &EvtRaritaSchwinger::getVector, "i"_a)
        .def("getSpinor", &EvtRaritaSchwinger::getSpinor, "i"_a)
        .def("setVector", &EvtRaritaSchwinger::setVector, "i"_a, "v"_a)
        .def("setSpinor", &EvtRaritaSchwinger::setSpinor, "i"_a, "sp"_a)
        .def("applyRotateEuler", &EvtRaritaSchwinger::applyRotateEuler, "alpha"_a,
             "beta"_a, "gamma"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector4R>(&EvtRaritaSchwinger::applyBoostTo),
             "p4"_a)
        .def("applyBoostTo",
             nb::overload_cast<const EvtVector3R>(&EvtRaritaSchwinger::applyBoostTo),
             "boost"_a)
        .def(
            "__add__",
            [](const EvtRaritaSchwinger& a, const EvtRaritaSchwinger& b) {
                return a + b;
            },
            nb::is_operator())
        .def(
            "__sub__",
            [](const EvtRaritaSchwinger& a, const EvtRaritaSchwinger& b) {
                return a - b;
            },
            nb::is_operator())
        .def(
            "__mul__",
            [](const EvtRaritaSchwinger& a, const EvtRaritaSchwinger& b) {
                return a * b;
            },
            nb::is_operator());
    add_repr(rarita);

    m.def(
        "dirProd",
        [](const EvtVector4R& v, const EvtDiracSpinor& u) { return dirProd(v, u); },
        "v"_a, "u"_a);
    m.def(
        "dirProd",
        [](const EvtVector4C& v, const EvtDiracSpinor& u) { return dirProd(v, u); },
        "v"_a, "u"_a);
    m.def(
        "EvtLeptonVACurrent",
        [](const EvtDiracSpinor& d, const EvtDiracSpinor& dp) {
            return EvtLeptonVACurrent(d, dp);
        },
        "d"_a, "dp"_a);
    m.def(
        "EvtLeptonVCurrent",
        [](const EvtDiracSpinor& d, const EvtDiracSpinor& dp) {
            return EvtLeptonVCurrent(d, dp);
        },
        "d"_a, "dp"_a);
    m.def(
        "EvtLeptonACurrent",
        [](const EvtDiracSpinor& d, const EvtDiracSpinor& dp) {
            return EvtLeptonACurrent(d, dp);
        },
        "d"_a, "dp"_a);
    m.def(
        "EvtLeptonSCurrent",
        [](const EvtDiracSpinor& d, const EvtDiracSpinor& dp) {
            return EvtLeptonSCurrent(d, dp);
        },
        "d"_a, "dp"_a);
    m.def(
        "EvtLeptonPCurrent",
        [](const EvtDiracSpinor& d, const EvtDiracSpinor& dp) {
            return EvtLeptonPCurrent(d, dp);
        },
        "d"_a, "dp"_a);
    m.def(
        "EvtLeptonTCurrent",
        [](const EvtDiracSpinor& d, const EvtDiracSpinor& dp) {
            return EvtLeptonTCurrent(d, dp);
        },
        "d"_a, "dp"_a);
}

// Overloads of boostTo() and rotateEuler() for all types, then for arrays
void bind_transformations(nb::module_& m) {
    m.def(
        "boostTo",
        [](const EvtVector4R& rs, const EvtVector4R& p4, bool inverse) {
            return boostTo(rs, p4, inverse);
        },
        "rs"_a, "p4"_a, "inverse"_a = false,
        "Boost rs into the rest frame of p4, or out of it if inverse is true.");
    m.def(
        "boostTo",
        [](const EvtVector4R& rs, const EvtVector3R& boost, bool inverse) {
            return boostTo(rs, boost, inverse);
        },
        "rs"_a, "boost"_a, "inverse"_a = false);
    m.def(
        "boostTo",
        [](const EvtVector4C& e, const EvtVector4R& p4) { return boostTo(e, p4); }, "e"_a,
        "p4"_a);
    m.def(
        "boostTo",
        [](const EvtVector4C& e, const EvtVector3R& boost) { return boostTo(e, boost); },
        "e"_a, "boost"_a);
    m.def(
        "boostTo",
        [](const EvtTensor4C& e, const EvtVector4R& p4) { return boostTo(e, p4); }, "e"_a,
        "p4"_a);
    m.def(
        "boostTo",
        [](const EvtTensor4C& e, const EvtVector3R& boost) { return boostTo(e, boost); },
        "e"_a, "boost"_a);
    m.def(
        "boostTo",
        [](const EvtDiracSpinor& sp, const EvtVector4R& p4) { return boostTo(sp, p4); },
        "sp"_a, "p4"_a);
    m.def(
        "boostTo",
        [](const EvtDiracSpinor& sp, const EvtVector3R& boost) {
            return boostTo(sp, boost);
        },
        "sp"_a, "boost"_a);
    m.def(
        "boostTo",
        [](const EvtRaritaSchwinger& rs, const EvtVector4R& p4) {
            return boostTo(rs, p4);
        },
        "rs"_a, "p4"_a);
    m.def(
        "boostTo",
        [](const EvtRaritaSchwinger& rs, const EvtVector3R& boost) {
            return boostTo(rs, boost);
        },
        "rs"_a, "boost"_a);
    m.def(
        "boostTo",
        [](nb::handle rs, nb::handle p4, bool inverse) {
            return map_vectors(
                [inverse](const EvtVector4R& r, const EvtVector4R& p) {
                    return boostTo(r, p, inverse);
                },
                rs, p4);
        },
        "rs"_a, "p4"_a, "inverse"_a = false,
        nb::sig("def boostTo(rs: " ARRAY ", p4: " ARRAY
                ", inverse: bool = False) -> " FLOATS),
        "Boost arrays of four-vectors with shape (..., 4), which broadcast against each "
        "other.");

    m.def(
        "rotateEuler",
        [](const EvtVector4R& rs, double alpha, double beta, double gamma) {
            return rotateEuler(rs, alpha, beta, gamma);
        },
        "rs"_a, "alpha"_a, "beta"_a, "gamma"_a);
    m.def(
        "rotateEuler",
        [](const EvtVector3R& v, double phi, double theta, double ksi) {
            return rotateEuler(v, phi, theta, ksi);
        },
        "v"_a, "phi"_a, "theta"_a, "ksi"_a);
    m.def(
        "rotateEuler",
        [](const EvtVector3C& v, double phi, double theta, double ksi) {
            return rotateEuler(v, phi, theta, ksi);
        },
        "v"_a, "phi"_a, "theta"_a, "ksi"_a);
    m.def(
        "rotateEuler",
        [](const EvtVector4C& e, double alpha, double beta, double gamma) {
            return rotateEuler(e, alpha, beta, gamma);
        },
        "e"_a, "alpha"_a, "beta"_a, "gamma"_a);
    m.def(
        "rotateEuler",
        [](const EvtTensor3C& v, double phi, double theta, double ksi) {
            return EvtGenFunctions::rotateEuler(v, phi, theta, ksi);
        },
        "v"_a, "phi"_a, "theta"_a, "ksi"_a);
    m.def(
        "rotateEuler",
        [](const EvtTensor4C& e, double alpha, double beta, double gamma) {
            return rotateEuler(e, alpha, beta, gamma);
        },
        "e"_a, "alpha"_a, "beta"_a, "gamma"_a);
    m.def(
        "rotateEuler",
        [](const EvtDiracSpinor& sp, double alpha, double beta, double gamma) {
            return rotateEuler(sp, alpha, beta, gamma);
        },
        "sp"_a, "alpha"_a, "beta"_a, "gamma"_a);
    m.def(
        "rotateEuler",
        [](const EvtRaritaSchwinger& rs, double alpha, double beta, double gamma) {
            return rotateEuler(rs, alpha, beta, gamma);
        },
        "rs"_a, "alpha"_a, "beta"_a, "gamma"_a);
    m.def("rotateEuler", &rotate_vectors, "rs"_a, "alpha"_a, "beta"_a, "gamma"_a,
          nb::sig("def rotateEuler(rs: " ARRAY ", alpha: " ARRAY ", beta: " ARRAY
                  ", gamma: " ARRAY ") -> " FLOATS),
          "Rotate arrays of four-vectors with shape (..., 4) by arrays of angles, which "
          "broadcast against each other.");
}

}  // namespace

void bind_vectors(nb::module_& m) {
    bind_real_vectors(m);
    bind_complex_vectors(m);
    bind_tensors(m);
    bind_spinors(m);
    bind_transformations(m);
}

}  // namespace pyevtgen

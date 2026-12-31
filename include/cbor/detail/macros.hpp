// The macros of the attributes that only some compilers know, and what the compiler can do.
#ifndef CBOR_DETAIL_MACROS_HPP
#define CBOR_DETAIL_MACROS_HPP

#include <version>

#if defined(__GNUC__) && !defined(__clang__)
#define CBOR_FLATTEN [[gnu::flatten]]
#define CBOR_ALWAYS_INLINE [[gnu::always_inline]]
#else
#define CBOR_FLATTEN
#define CBOR_ALWAYS_INLINE
#endif
#define CBOR_COLD [[gnu::cold]]
#define CBOR_NOINLINE [[gnu::noinline]]

#if defined(__clang__)
#define CBOR_VIEW [[gsl::Pointer]]
#else
#define CBOR_VIEW
#endif

#if defined(__clang__) && defined(__has_cpp_attribute) && __has_cpp_attribute(clang::lifetime_capture_by)
#define CBOR_CAPTURED_BY(value) [[clang::lifetime_capture_by(value)]]
#else
#define CBOR_CAPTURED_BY(value)
#endif

#if defined(__clang__)
#define CBOR_LIFETIMEBOUND [[clang::lifetimebound]]
#else
#define CBOR_LIFETIMEBOUND
#endif

#if defined(__cpp_deleted_function) && __cplusplus > 202302L
#define CBOR_DELETED(reason) delete (reason)
#else
#define CBOR_DELETED(reason) delete
#endif

#if defined(__cpp_impl_reflection) && __has_include(<simd>)
#define CBOR_HAS_REFLECTION_AND_SIMD
#endif

#if defined(_GLIBCXX_ASSERTIONS)
#define CBOR_HARDENED
#elif defined(_LIBCPP_HARDENING_MODE)
#if _LIBCPP_HARDENING_MODE != _LIBCPP_HARDENING_MODE_NONE
#define CBOR_HARDENED
#endif
#elif defined(_MSVC_STL_HARDENING)
#if _MSVC_STL_HARDENING
#define CBOR_HARDENED
#endif
#endif
#if defined(_FORTIFY_SOURCE) && !defined(CBOR_HARDENED)
#if _FORTIFY_SOURCE > 0
#define CBOR_HARDENED
#endif
#endif

#if defined(CBOR_HARDENED) && defined(CBOR_HAS_SIMDUTF)
#define CBOR_CHECKS_UTF8
#endif

#endif

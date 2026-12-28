// The macros of the attributes that only some compilers know, and what the compiler can do.
#ifndef CBOR_DETAIL_MACROS_HPP
#define CBOR_DETAIL_MACROS_HPP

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

#if defined(__cpp_impl_reflection) && __has_include(<simd>)
#define CBOR_HAS_REFLECTION_AND_SIMD
#endif

#endif

// The cursor over encoded bytes, and the read and the write of each data item (RFC 8949, sections 3, 3.1
// and 3.3).
// https://www.rfc-editor.org/rfc/rfc8949#section-3
#ifndef CBOR_CORE_HPP
#define CBOR_CORE_HPP

#include "detail/bignum.hpp"
#include "detail/find_the_error.hpp"
#include "detail/floating_point.hpp"
#include "detail/tagged_item.hpp"
#include "detail/times.hpp"
#include "detail/typed_array.hpp"
#include "detail/utf8.hpp"
#include "detail/write.hpp"

#if defined(WITH_GMP)
#include "gmp.hpp"
#endif

#endif

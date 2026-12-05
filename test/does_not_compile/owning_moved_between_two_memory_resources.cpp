// A cbor::owning keeps the bytes that its value points into. A move assignment keeps those bytes in place only
// where the allocator moves with them or every allocator is equal. A std::pmr::vector copies its bytes where the
// two memory resources differ, and the views would stay in the source, so its move assignment must not compile;
// the one of a std::vector must.
#include <cbor/structs.hpp>

#include <memory_resource>
#include <string_view>
#include <utility>
#include <vector>

#ifdef WRONG_USE
using bytes = std::pmr::vector<std::byte>;
#else
using bytes = std::vector<std::byte>;
#endif

void use(cbor::owning<std::string_view, bytes> &to, cbor::owning<std::string_view, bytes> &from)
{
    to = std::move(from);
}

// A cbor::tagged_item with no tag would be its content alone, and a reader of the type would expect a tag on the
// wire that never comes. So cbor::untagged must not compile as the tag of a cbor::tagged_item; a tag number
// must.
#include <cbor/structs.hpp>

#include <string>
#include <vector>

#ifdef WRONG_USE
using item = cbor::tagged_item<std::string, cbor::untagged>;
#else
using item = cbor::tagged_item<std::string, 3706>;
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, item{"text"});
}

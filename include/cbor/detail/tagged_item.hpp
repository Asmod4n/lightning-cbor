// The tagged data item (RFC 8949, section 3.4).
// https://www.rfc-editor.org/rfc/rfc8949#section-3.4
#ifndef CBOR_DETAIL_TAGGED_ITEM_HPP
#define CBOR_DETAIL_TAGGED_ITEM_HPP

#include "concepts.hpp"

#include <concepts>

namespace cbor
{

/// The type that `cbor::tagged_item<T, Tag>` names, with its tag in one form.
template <class T, detail::tag_of_the_type Tag>
    requires(Tag.requirement != detail::tag_requirement::not_a_tag &&
             detail::is_a_tag_for_the_user(Tag.number))
struct basic_tagged_item {
    static_assert(!detail::structure<T>,
                  "cbor: a struct names its own tag, and a cbor::tagged_item holds no struct");
    T content;
    template <std::same_as<T> U> constexpr bool operator==(const basic_tagged_item<U, Tag> &other) const
    {
        return content == other.content;
    }
};

} // namespace cbor

#endif

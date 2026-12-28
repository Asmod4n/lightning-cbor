// The read of the items of a type of cbor::schema where they lie in the message.
#ifndef CBOR_DETAIL_SCHEMA_VIEWS_HPP
#define CBOR_DETAIL_SCHEMA_VIEWS_HPP

#include "schema_skip.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace cbor::detail
{

struct viewed_message {
    std::span<const std::byte> bytes{};
    decode_result first_error{0, errc::unexpected_end};

    constexpr bool has_an_error() const noexcept { return first_error.ec != errc{}; }
    CBOR_COLD CBOR_NOINLINE constexpr void
    note_an_error_at_the_entry(errc ec, std::span<const std::byte> entry) noexcept
    {
        if (!has_an_error())
            first_error = {place_in(bytes, entry), ec};
    }
};

struct report_at_the_entry {
    static constexpr bool is_wanted = false;
    std::span<const std::byte> entry;
    viewed_message *message;
    constexpr void operator()(errc ec, std::size_t) const noexcept
    {
        message->note_an_error_at_the_entry(ec, entry);
    }
};

template <std::size_t Size> inline constexpr std::array<std::byte, Size> bytes_of_zero{};

template <class T, auto Member> consteval std::size_t index_of_the_member()
{
    std::size_t found = count_of_members<T>;
    std::allocator<T> storage;
    T *const place = storage.allocate(1);
    const auto compare_the_place = [&]<std::size_t I>(std::in_place_index_t<I>) {
        if constexpr (std::same_as<decltype(Member), type_of_member<I, T> T::*>)
            if (std::addressof(place->*Member) == std::addressof(member<I>(*place)))
                found = I;
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (compare_the_place(std::in_place_index<I>), ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    storage.deallocate(place, 1);
    return found;
}

template <class T, auto Member>
concept member_on_the_wire = std::is_member_object_pointer_v<decltype(Member)> &&
                             index_of_the_member<T, Member>() < count_of_members<T>;

template <class M> constexpr auto read_in_place(std::span<const std::byte> item, report_at_the_entry report);

template <std::size_t Least>
    requires(Least > 0)
constexpr std::span<const std::byte> bytes_that_hold(std::span<const std::byte> item,
                                                     std::uint32_t offset) noexcept
{
    if (std::uint64_t{offset} + Least > item.size()) [[unlikely]]
        return {};
    return item.subspan(offset);
}

template <string M>
constexpr auto read_the_string_in_place_at(std::span<const std::byte> item, std::uint32_t offset,
                                           report_at_the_entry report) noexcept
{
    std::span<const std::byte> content{};
    const std::uint64_t place = std::uint64_t{offset} + size_of_an_offset;
    if (place > item.size()) [[unlikely]] {
        report(errc::unexpected_end, 0);
    } else {
        const std::uint64_t size = std::uint64_t{argument_after_the_head_at<std::uint32_t, 0>(
                                       item.subspan(offset).template first<size_of_an_offset>())} *
                                   size_of_an_element<M>();
        if (place + size > item.size()) [[unlikely]]
            report(errc::unexpected_end, 0);
        else
            content = item.subspan(static_cast<std::size_t>(place), static_cast<std::size_t>(size));
    }
    if constexpr (text_string<M>)
        return std::string_view{view_as<char>(content)};
    else
        return view_as<std::ranges::range_value_t<M>>(content);
}

template <class T> class CBOR_VIEW struct_in_place
{
    static constexpr std::size_t size = size_of_the_fixed_part<T>();
    std::span<const std::byte> item;
    viewed_message *message;

    constexpr struct_in_place(std::span<const std::byte> that_holds_the_fixed_part,
                              viewed_message *viewed) noexcept
        : item{that_holds_the_fixed_part}, message{viewed}
    {
    }
    template <class Container> friend class elements_in_place;

  public:
    constexpr struct_in_place(std::span<const std::byte> from, report_at_the_entry report) noexcept
        : item{from}, message{report.message}
    {
        if (from.size() < size) [[unlikely]] {
            report(errc::unexpected_end, 0);
            item = bytes_of_zero<size>;
        }
    }
    /// Gives the member that `Member` names, as `cbor::schema::view::get` does.
    template <auto Member>
        requires member_on_the_wire<T, Member>
    CBOR_FLATTEN constexpr auto get() const
    {
        constexpr std::size_t index = index_of_the_member<T, Member>();
        constexpr std::size_t offset = offset_of_the_member<T, index>();
        using type = type_of_member<index, T>;
        const std::span<const std::byte, size> all = item.first<size>();
        if constexpr (has_a_fixed_size<type>) {
            type value{};
            load<type, offset>(all, value);
            return value;
        } else if constexpr (string<type>) {
            return read_the_string_in_place_at<type>(
                item, argument_after_the_head_at<std::uint32_t, offset>(all),
                report_at_the_entry{part<offset, size_of_an_offset>(all), message});
        } else {
            return read_in_place<type>(
                bytes_from(item, argument_after_the_head_at<std::uint32_t, offset>(all)),
                report_at_the_entry{part<offset, size_of_an_offset>(all), message});
        }
    }
};

template <class Container> constexpr std::size_t size_of_an_entry_of() noexcept
{
    if constexpr (container_of_elements_of_one_size<Container>)
        return size_of_an_element<Container>();
    else
        return size_of_an_offset;
}

template <class Container>
constexpr auto read_the_element_in_place(std::span<const std::byte, size_of_an_entry_of<Container>()> entry,
                                         std::span<const std::byte> item, viewed_message *message)
{
    const report_at_the_entry report{entry, message};
    if constexpr (typed_vector<Container>) {
        return from_little_endian<std::ranges::range_value_t<Container>>(entry);
    } else if constexpr (map<Container>) {
        using key_type = typename Container::key_type;
        using mapped_type = typename Container::mapped_type;
        if constexpr (map_of_fixed_pairs<Container>)
            return std::pair{
                read_in_place<key_type>(entry, report),
                read_in_place<mapped_type>(entry.template last<encoded_size_of<mapped_type>()>(), report)};
        else
            return std::pair{
                read_in_place<key_type>(item, report),
                read_in_place<mapped_type>(skip_schema<key_type>(start_at(item)).remaining_bytes(), report)};
    } else if constexpr (container_of_elements_of_one_size<Container>) {
        return read_in_place<std::ranges::range_value_t<Container>>(entry, report);
    } else {
        return read_in_place<std::ranges::range_value_t<Container>>(item, report);
    }
}

template <class Container> consteval std::size_t least_size_of_an_element_in_place() noexcept
{
    if constexpr (map<Container>)
        return least_size_of_a_dynamic_element<typename Container::key_type>();
    else
        return least_size_of_a_dynamic_element<std::ranges::range_value_t<Container>>();
}

template <class Container> class CBOR_VIEW elements_in_place : public std::ranges::view_base
{
    static constexpr bool elements_have_one_size = container_of_elements_of_one_size<Container>;
    static constexpr std::size_t size_of_an_entry = size_of_an_entry_of<Container>();
    std::span<const std::byte> item;
    std::span<const std::byte> entries{};
    viewed_message *message;

    static constexpr std::span<const std::byte> find_the_entries(std::span<const std::byte> item,
                                                                 report_at_the_entry report) noexcept
    {
        std::uint32_t count = 0;
        if constexpr (elements_have_one_size) {
            constexpr std::size_t size_of_one =
                typed_vector<Container> ? sizeof(std::byte) : size_of_an_entry;
            const std::span<const std::byte> found =
                split_at_the_counted_items_or_report<false, major_type_of_the_container<Container>,
                                                     size_of_one>(
                    split_at(start_at(item), tag_head_of<Container>.size()).rest(), count, item, report)
                    .front();
            if constexpr (typed_vector<Container>)
                return found.first(found.size() - found.size() % size_of_an_entry);
            else
                return found;
        } else {
            return split_at_the_counted_items_or_report<false, major_type::array, size_of_an_entry>(
                       split_at(start_at(item), head_of_an_array_of_two.size()).rest(), count, item, report)
                .front();
        }
    }

  public:
    constexpr elements_in_place(std::span<const std::byte> from, report_at_the_entry report) noexcept
        : item{from}, entries{find_the_entries(from, report)}, message{report.message}
    {
    }

    class CBOR_VIEW iterator
    {
        std::span<const std::byte> item;
        std::span<const std::byte> entries;
        viewed_message *message;
        std::span<const std::byte> element{};
        bool stands_on_an_element = false;

        constexpr void find_the_element() noexcept
        {
            if constexpr (!elements_have_one_size) {
                stands_on_an_element = false;
                if (entries.empty() || message->has_an_error())
                    return;
                const auto entry = entries.template first<size_of_an_entry>();
                element = bytes_that_hold<least_size_of_an_element_in_place<Container>()>(
                    item, argument_after_the_head_at<std::uint32_t, 0>(entry));
                if (element.empty()) [[unlikely]] {
                    message->note_an_error_at_the_entry(errc::unexpected_end, entry);
                    return;
                }
                stands_on_an_element = true;
            }
        }

      public:
        using iterator_concept = std::input_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = decltype(read_the_element_in_place<Container>(
            std::declval<std::span<const std::byte, size_of_an_entry>>(), {}, nullptr));

        constexpr iterator(std::span<const std::byte> list, std::span<const std::byte> all_entries,
                           viewed_message *viewed) noexcept
            : item{list}, entries{all_entries}, message{viewed}
        {
            find_the_element();
        }
        constexpr value_type operator*() const
        {
            if (*this == std::default_sentinel) [[unlikely]]
                throw_invalid_argument(view_has_no_such_element);
            if constexpr (!elements_have_one_size && !map<Container> &&
                          structure<std::ranges::range_value_t<Container>>)
                return value_type{element, message};
            else
                return read_the_element_in_place<Container>(entries.template first<size_of_an_entry>(),
                                                            element, message);
        }
        constexpr iterator &operator++() noexcept
        {
            entries = entries.subspan(size_of_an_entry);
            find_the_element();
            return *this;
        }
        constexpr void operator++(int) noexcept { ++*this; }
        constexpr bool operator==(std::default_sentinel_t) const noexcept
        {
            if constexpr (elements_have_one_size)
                return entries.empty();
            else
                return !stands_on_an_element;
        }
    };

    constexpr iterator begin() const noexcept { return {item, entries, message}; }
    constexpr std::default_sentinel_t end() const noexcept { return {}; }
    /// The count of elements that the message names. A loop ends earlier where an element does not lie inside
    /// the message.
    constexpr std::size_t size() const noexcept { return entries.size() / size_of_an_entry; }
    constexpr bool empty() const noexcept { return entries.empty(); }
    /// Gives the element at `index`. An `index` that is not below `size()` is a wrong use and throws
    /// `std::invalid_argument`.
    constexpr typename iterator::value_type operator[](std::size_t index) const
    {
        if (index >= size()) [[unlikely]]
            throw_invalid_argument(view_has_no_such_element);
        const auto entry = entries.subspan(index * size_of_an_entry).template first<size_of_an_entry>();
        if constexpr (elements_have_one_size)
            return read_the_element_in_place<Container>(entry, {}, message);
        else
            return read_the_element_in_place<Container>(
                entry, bytes_from(item, argument_after_the_head_at<std::uint32_t, 0>(entry)), message);
    }
};

template <class M> constexpr auto read_in_place(std::span<const std::byte> item, report_at_the_entry report)
{
    if constexpr (has_a_fixed_size<M>) {
        constexpr std::size_t size = encoded_size_of<M>();
        M value{};
        if (item.size() < size) [[unlikely]]
            report(errc::unexpected_end, 0);
        else
            load<M, 0>(item.first<size>(), value);
        return value;
    } else if constexpr (string<M>) {
        return read_the_string_in_place_at<M>(item, 0, report);
    } else if constexpr (is_a_tagged_item<M>) {
        return read_in_place<content_of_t<M>>(
            split_at(start_at(item), tag_head_of<M>.size()).rest().remaining_bytes(), report);
    } else if constexpr (is_an_optional<M>) {
        using content = decltype(read_in_place<typename M::value_type>(item, report));
        if (item.empty()) [[unlikely]] {
            report(errc::unexpected_end, 0);
            return std::optional<content>{};
        }
        if (start_at(item).starts_with(initial_byte_of_null))
            return std::optional<content>{};
        return std::optional<content>{read_in_place<typename M::value_type>(item, report)};
    } else if constexpr (is_a_variant<M>) {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            using alternatives =
                std::variant<decltype(read_in_place<std::variant_alternative_t<I, M>>(item, report))...>;
            std::optional<alternatives> value;
            std::ignore = read_the_selected_alternative<false>(
                std::type_identity<M>{}, start_at(item), item, report,
                [&]<std::size_t Selected>(std::in_place_index_t<Selected>, cursor<std::byte> at) {
                    value.emplace(
                        std::in_place_index<Selected>,
                        read_in_place<std::variant_alternative_t<Selected, M>>(at.remaining_bytes(), report));
                    return at;
                });
            if (!value) [[unlikely]]
                value.emplace(std::in_place_index<0>,
                              read_in_place<std::variant_alternative_t<0, M>>({}, report));
            return *std::move(value);
        }(std::make_index_sequence<std::variant_size_v<M>>{});
    } else if constexpr (tuple_in_order<M>) {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            cursor<std::byte> next = split_at(start_at(item), heads_of<M>.size()).rest();
            const auto read_the_next = [&]<std::size_t At>(std::in_place_index_t<At>) {
                const std::span<const std::byte> from = next.remaining_bytes();
                next = skip_schema<type_of_member<At, M>>(std::move(next));
                return read_in_place<type_of_member<At, M>>(from, report);
            };
            return std::tuple<decltype(read_the_next(std::in_place_index<I>))...>{
                read_the_next(std::in_place_index<I>)...};
        }(std::make_index_sequence<count_of_members<M>>{});
    } else if constexpr (structure<M>) {
        return struct_in_place<M>{item, report};
    } else {
        return elements_in_place<M>{item, report};
    }
}

struct reader_of_a_view {
    template <bool types_are_checked, class T, byte B>
    static constexpr decode_result read(std::span<const B> encoded, viewed_message &message)
    {
        const decode_result r = find_the_end<types_are_checked, T>(encoded);
        message = r ? viewed_message{view_as<std::byte>(encoded.first(r.offset)), r} : viewed_message{{}, r};
        return r;
    }

  private:
    template <bool types_are_checked, class T, byte B>
    static constexpr decode_result find_the_end(std::span<const B> encoded)
    {
        if constexpr (types_are_checked) {
            no_report quiet;
            const cursor<B> end = check_schema<T>(start_at(encoded), encoded, quiet);
            if (end) [[likely]]
                return {place_in(encoded, end), errc{}};
            report_of_the_error report;
            std::ignore = check_schema<T>(start_at(encoded), encoded, report);
            return report.found;
        } else {
            const cursor<B> end = skip_schema<T>(start_at(encoded));
            if (!end) [[unlikely]]
                return {encoded.size(), errc::unexpected_end};
            if (place_in(encoded, end) < size_of_the_fixed_part<T>()) [[unlikely]]
                return {0, errc::incorrect_type};
            return {place_in(encoded, end), errc{}};
        }
    }
};

} // namespace cbor::detail

template <class Container>
inline constexpr bool std::ranges::disable_sized_range<cbor::detail::elements_in_place<Container>> = true;
template <class Container>
inline constexpr bool std::ranges::enable_borrowed_range<cbor::detail::elements_in_place<Container>> = true;

#endif

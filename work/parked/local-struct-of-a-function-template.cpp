#include <array>
#include <cstdint>
#include <meta>

template <class T>
inline constexpr auto public_members =
    std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unprivileged()));

template <class T> auto first_member(T number)
{
    struct account {
        T balance;
    };
    account value{number};
    return value.[:public_members<account>[0]:];
}

int main()
{
    return first_member<std::uint32_t>(5) == 5 && first_member<std::int64_t>(-5) == -5 ? 0 : 1;
}

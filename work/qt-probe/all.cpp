#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtWidgets/QtWidgets>
#include <meta>
#include <cstdio>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
constexpr auto ctx = std::meta::access_context::unprivileged();
consteval bool plain_method(std::meta::info m) {
    return is_function(m) && !is_static_member(m) && has_identifier(m) && !is_special_member_function(m) && !is_operator_function(m) && !is_deleted(m);
}
consteval bool setter_name_matches(std::string_view g, std::string_view s) {
    constexpr std::string_view set = "set";
    if (!s.starts_with(set)) return false;
    s.remove_prefix(set.size());
    if (s.size() == g.size() && !g.empty() && (s[0] | 0x20) == g[0] && s.substr(1) == g.substr(1)) return true;
    constexpr std::string_view is = "is";
    if (g.starts_with(is) && s == g.substr(is.size())) return true;
    return false;
}
consteval std::size_t count_pairs(std::meta::info type) {
    std::size_t pairs = 0;
    auto ms = members_of(type, ctx);
    for (auto g : ms) {
        if (!plain_method(g) || !is_const(g) || parameters_of(g).size() != 0 || return_type_of(g) == ^^void) continue;
        std::size_t n = 0;
        for (auto s : ms) {
            if (!plain_method(s) || is_const(s) || parameters_of(s).size() != 1) continue;
            if (!setter_name_matches(identifier_of(g), identifier_of(s))) continue;
            if (remove_cvref(type_of(parameters_of(s)[0])) != remove_cvref(return_type_of(g))) continue;
            ++n;
        }
        if (n == 1) ++pairs;
    }
    return pairs;
}
struct totals {
    std::size_t classes, aggregates, with_public_data, only_public_data, default_made, copied, with_pairs, with_pairs_and_made, qobjects, with_five_pairs;
};
consteval totals count_all() {
    totals t{};
    for (auto m : members_of(^^::, ctx)) {
        if (!is_type(m) || !has_identifier(m) || is_type_alias(m)) continue;
        if (!is_class_type(m) || !is_complete_type(m)) continue;
        if (!identifier_of(m).starts_with("Q")) continue;
        ++t.classes;
        const bool aggregate = is_aggregate_type(m);
        t.aggregates += aggregate;
        const std::size_t public_data = nonstatic_data_members_of(m, ctx).size();
        const std::size_t all_data = nonstatic_data_members_of(m, std::meta::access_context::unchecked()).size();
        t.with_public_data += public_data != 0;
        t.only_public_data += public_data != 0 && public_data == all_data;
        const bool made = is_default_constructible_type(m);
        t.default_made += made;
        t.copied += is_copy_constructible_type(m);
        const std::size_t pairs = count_pairs(m);
        t.with_pairs += pairs != 0;
        t.with_pairs_and_made += pairs != 0 && made;
        t.with_five_pairs += pairs >= 5;
        t.qobjects += is_base_of_type(^^QObject, m);
    }
    return t;
}
consteval std::string number(std::size_t n) { std::string out; do { out.insert(out.begin(), static_cast<char>('0' + n % 10)); n /= 10; } while (n != 0); return out; }
consteval std::string_view report() {
    const totals t = count_all();
    std::string out = "classes " + number(t.classes) + ", from QObject " + number(t.qobjects) + ", aggregates " + number(t.aggregates) +
        ", with public data " + number(t.with_public_data) + ", data all public " + number(t.only_public_data) +
        ", default constructor " + number(t.default_made) + ", copy constructor " + number(t.copied) +
        ", with a getter-setter pair " + number(t.with_pairs) + ", of these with a default constructor " + number(t.with_pairs_and_made) +
        ", with five pairs or more " + number(t.with_five_pairs);
    return std::define_static_string(out);
}
static_assert(false, report());

#include <meta>
#include <cstdio>
#include <string_view>
#include <vector>
#include <QtCore/QPoint>
#include <QtCore/QRect>
#include <QtCore/QSize>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtCore/QString>
#include <QtWidgets/QWidget>
constexpr auto ctx = std::meta::access_context::unprivileged();
consteval bool plain_method(std::meta::info m) {
    return is_function(m) && !is_static_member(m) && has_identifier(m) && !is_special_member_function(m) && !is_operator_function(m) && !is_deleted(m);
}
consteval bool setter_name_matches(std::string_view g, std::string_view s) {
    constexpr std::string_view set = "set";
    if (!s.starts_with(set)) return false;
    s.remove_prefix(set.size());
    if (s.size() == g.size() && (s[0] | 0x20) == g[0] && s.substr(1) == g.substr(1)) return true;
    constexpr std::string_view is = "is";
    if (g.starts_with(is) && s == g.substr(is.size())) return true;
    return false;
}
struct counts { std::size_t methods, getters, pairs, ambiguous; };
template <class T> consteval counts count_pairs() {
    counts c{};
    auto ms = members_of(^^T, ctx);
    for (auto g : ms) {
        if (!plain_method(g)) continue;
        ++c.methods;
        if (!is_const(g) || parameters_of(g).size() != 0 || return_type_of(g) == ^^void) continue;
        ++c.getters;
        std::size_t n = 0;
        for (auto s : ms) {
            if (!plain_method(s) || is_const(s) || parameters_of(s).size() != 1) continue;
            if (!setter_name_matches(identifier_of(g), identifier_of(s))) continue;
            if (remove_cvref(type_of(parameters_of(s)[0])) != remove_cvref(return_type_of(g))) continue;
            ++n;
        }
        if (n == 1) ++c.pairs;
        if (n > 1) ++c.ambiguous;
    }
    return c;
}
template <class T> void show(const char *name) {
    constexpr counts c = count_pairs<T>();
    std::printf("%-8s public methods %zu, const getters with no parameter %zu, paired with one setter %zu, with several setters %zu\n", name, c.methods, c.getters, c.pairs, c.ambiguous);
}
template <class T> void list() {
    template for (constexpr auto g : define_static_array(members_of(^^T, ctx))) {
        if constexpr (plain_method(g) && is_const(g) && parameters_of(g).size() == 0) {
            constexpr const char *n = std::define_static_string(identifier_of(g));
            constexpr const char *r = std::define_static_string(display_string_of(return_type_of(g)));
            constexpr bool ne = is_noexcept(g);
            std::printf("  getter %s -> %s%s\n", n, r, ne ? " noexcept" : "");
        }
    }
}
int main() {
    show<QPoint>("QPoint"); show<QSize>("QSize"); show<QRect>("QRect"); show<QColor>("QColor"); show<QFont>("QFont"); show<QString>("QString"); show<QWidget>("QWidget");
    list<QPoint>(); list<QRect>();
    QPoint p; p.[: ^^QPoint::setX :](7);
    std::printf("p.x() = %d\n", p.x());
}

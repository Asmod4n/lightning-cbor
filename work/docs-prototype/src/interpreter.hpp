// A minimal interpreter of the examples. It reads one statement after the other: a variable, or an expression. An
// expression is a value, a variable with its members, or a call of the library. The last value is the output.
#pragma once

#include "calls.hpp"

#include <algorithm>
#include <charconv>
#include <forward_list>
#include <optional>

namespace interpreter
{

struct place_of_an_error {
    std::size_t begin;
    std::size_t end;
    std::string why;
};
struct outcome {
    std::string printed;
    std::string messages;
    std::vector<std::size_t> lines_that_ran;
    std::optional<place_of_an_error> error;
};

struct member {
    type of;
    std::string_view name;
    type kind;
};
inline constexpr member members[] = {
    {type::sensor, "id", type::number},     {type::sensor, "name", type::text},
    {type::sensor, "places", type::texts},  {type::result, "offset", type::number},
    {type::result, "ec", type::error},      {type::text, "size()", type::number},
    {type::texts, "size()", type::number},  {type::bytes, "size()", type::number},
    {type::date_time, "local", type::time}, {type::period, "start", type::time},
    {type::period, "end", type::time},      {type::period, "contains(", type::truth},
};
struct name_of_a_type {
    std::string_view name;
    type kind;
};
inline constexpr name_of_a_type names_of_types[] = {{"sensor", type::sensor},
                                                    {"std::string", type::text},
                                                    {"std::uint32_t", type::number},
                                                    {"std::vector<std::byte>", type::bytes},
                                                    {"std::vector<std::string>", type::texts},
                                                    {"cbor::date_time", type::date_time},
                                                    {"cbor::local_period", type::period}};
inline constexpr std::string_view errors[] = {
    "{}", "not_well_formed", "unexpected_end", "incorrect_type", "result_out_of_range", "indefinite_length",
    "duplicate_key", "path_not_found", "key_not_found", "value_too_large", "invalid_utf8", "nested_too_deep",
    "shared_value_not_supported", "not_valid_path", "not_valid_edn", "invalid_argument"};

class program
{
    struct variable {
        std::string_view name;
        value held;
        bool is_const;
    };

    std::string_view source;
    std::size_t at = 0;
    std::size_t token = 0;
    std::forward_list<variable> variables;
    std::string why;
    outcome result;
    // For the completions: the type before a '.' at the end of the source, and a text that is not closed there.
    std::optional<type> point;
    bool is_in_a_text = false;

    static bool is_a_letter(char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    }
    [[noreturn]] void refuse(const char *reason) const { throw wrong_use{reason}; }

    // The next word, text or sign.
    std::string_view next()
    {
        while (at < source.size() && (source[at] <= ' ' || source.substr(at).starts_with("//")))
            at = source[at] == '/' ? std::min(source.find('\n', at), source.size()) : at + 1;
        token = at;
        if (at == source.size())
            return {};
        if (source[at] == '"') {
            for (++at; at < source.size() && source[at] != '"'; ++at)
                if (source[at] == '\\')
                    ++at;
            if (at >= source.size()) {
                at = source.size();
                is_in_a_text = true;
                refuse("the text has no closing '\"'");
            }
            ++at;
        } else if (is_a_letter(source[at])) {
            while (at < source.size() && (is_a_letter(source[at]) || source.substr(at).starts_with("::")))
                at += source[at] == ':' ? 2 : 1;
        } else {
            ++at;
        }
        return source.substr(token, at - token);
    }
    bool take(std::string_view word)
    {
        const std::size_t before = at;
        if (next() == word)
            return true;
        at = before;
        return false;
    }
    void expect(std::string_view word)
    {
        const std::size_t before = at;
        if (take(word))
            return;
        if (source.substr(before, token - before).contains('\n') || token == source.size())
            token = before == 0 ? 0 : before - 1;
        why = "expected '";
        (why += word) += '\'';
        throw wrong_use{nullptr};
    }

    std::string text(std::string_view word) const
    {
        if (!word.starts_with('"'))
            refuse("expected a text");
        std::string content;
        for (std::size_t i = 1; i + 1 < word.size(); ++i)
            content += word[i] != '\\' ? word[i] : word[++i] == 'n' ? '\n' : word[i];
        return content;
    }
    std::uint32_t number(std::string_view word) const
    {
        std::uint32_t n = 0;
        const auto [end, ec] = std::from_chars(word.data(), std::to_address(word.end()), n);
        if (ec != std::errc{} || end != std::to_address(word.end()))
            refuse("expected a number that fits into a std::uint32_t");
        return n;
    }
    // The start value of a type: a text, a number, or a list in braces.
    void fill(type kind, sensor &s)
    {
        if (kind == type::number) {
            s.id = number(next());
        } else if (kind == type::text) {
            s.name = text(next());
        } else {
            expect("{");
            for (std::size_t i = 0; !take("}"); ++i) {
                if (kind == type::texts)
                    s.places.push_back(text(next()));
                else if (i <= static_cast<std::size_t>(type::texts))
                    fill(static_cast<type>(i), s);
                else
                    refuse("sensor has only three members");
                if (!take(",")) {
                    expect("}");
                    break;
                }
            }
        }
    }

    variable *named(std::string_view name)
    {
        for (variable &v : variables)
            if (v.name == name)
                return &v;
        return nullptr;
    }
    // A type, or nothing when the word names none.
    std::optional<type> type_named(std::string_view word)
    {
        for (const name_of_a_type &t : names_of_types) {
            if (t.name.substr(0, t.name.find('<')) != word || !source.substr(token).starts_with(t.name))
                continue;
            at = token + t.name.size();
            return t.kind;
        }
        return std::nullopt;
    }

    // `kind` is one of the letters of function::arguments. The value of a variable that is written stands in the
    // variable, and each other value in `own`.
    value &argument(char kind, value &own)
    {
        const bool is_written = kind < 'a';
        value *v = &own;
        if (is_written) {
            variable *const found = named(next());
            if (!found)
                refuse("the function writes here, so a variable stands here");
            if (found->is_const)
                refuse("this variable is const, and the function writes to it");
            v = &found->held;
        } else {
            own = expression();
        }
        const char wanted = static_cast<char>(kind | ('a' - 'A'));
        if (wanted == 'm' && v->kind != type::bytes)
            refuse("a std::vector<std::byte> stands here");
        if (wanted == 's' && v->kind != type::sensor)
            refuse("cbor::schema takes a struct here");
        if (wanted == 't' && v->kind != type::text)
            refuse("a std::string stands here");
        if (wanted == 'd' && v->kind != type::date_time && v->kind != type::period)
            refuse("a cbor::date_time or a cbor::local_period stands here");
        return *v;
    }
    value call(const function &f)
    {
        std::string_view arguments = f.arguments;
        std::string path;
        if (arguments.starts_with('<')) {
            expect("<");
            path = text(next());
            arguments.remove_prefix(1);
            if (arguments.starts_with('<')) {
                expect(",");
                expect("sensor");
                arguments.remove_prefix(1);
            }
            expect(">");
        }
        expect("(");
        value own[2]{};
        value *given[2]{&own[0], &own[1]};
        for (std::size_t i = 0; i < arguments.size(); ++i) {
            if (i)
                expect(",");
            given[i] = &argument(arguments[i], own[i]);
        }
        const std::size_t last = token;
        expect(")");
        token = last;
        return {type::result, {}, {}, f.call(path, *given[0], *given[1])};
    }
    value expression()
    {
        const std::string_view word = next();
        value v{};
        if (word.starts_with('"')) {
            v.kind = type::text;
            v.whole.name = text(word);
        } else if (!word.empty() && word.front() >= '0' && word.front() <= '9') {
            v.whole.id = number(word);
        } else if (word == "sensor") {
            v.kind = type::sensor;
            fill(type::sensor, v.whole);
        } else if (const auto f = std::ranges::find(functions, word, &function::name); f != std::end(functions)) {
            v = call(*f);
        } else if (const variable *const found = named(word)) {
            v = found->held;
        } else {
            refuse(word == "struct" ? "a struct cannot be written by hand here; sensor is built in"
                                    : "this name is not known here; a compiler knows more C++ than this page");
        }
        for (;;) {
            if (take(".")) {
                if (at == source.size())
                    point = v.kind;
                select(v);
            } else if (v.kind == type::texts && take("[")) {
                const std::uint32_t index = number(next());
                if (index >= v.whole.places.size())
                    refuse("the vector has no element at this index");
                expect("]");
                v.whole.name = std::string{v.whole.places[index]};
                v.kind = type::text;
            } else {
                return v;
            }
        }
    }
    void select(value &v)
    {
        const std::string_view name = next();
        for (const member &m : members) {
            if (m.of != v.kind || m.name.substr(0, m.name.find('(')) != name)
                continue;
            if (name == "size") {
                expect("(");
                expect(")");
                v.whole.id = static_cast<std::uint32_t>(v.kind == type::text    ? v.whole.name.size()
                                                        : v.kind == type::texts ? v.whole.places.size()
                                                                                : v.message.size());
            } else if (name == "start" || name == "end") {
                v.clock.local = name == "start" ? v.between.start : v.between.end;
            } else if (name == "contains") {
                expect("(");
                const value time = expression();
                if (time.kind != type::time)
                    refuse("a time stands here, such as the member local of a cbor::date_time");
                expect(")");
                v.whole.id = v.between.contains(time.clock.local);
            } else if (name == "offset") {
                v.whole.id = static_cast<std::uint32_t>(v.result.offset);
            }
            v.kind = m.kind;
            return;
        }
        refuse("this type has no such member");
    }

    static void append(std::string &to, std::size_t number)
    {
        std::array<char, std::numeric_limits<std::size_t>::digits10 + 1> digits;
        to.append(digits.data(), std::to_chars(digits.data(), std::to_address(digits.end()), number).ptr);
    }
    static void append(std::string &to, const std::string &text)
    {
        to += '"';
        for (const char c : text) {
            if (c == '"' || c == '\\' || c == '\n')
                to += '\\';
            to += c == '\n' ? 'n' : c;
        }
        to += '"';
    }
    static void append_with_zeros(std::string &to, std::size_t number, std::size_t least_size)
    {
        std::string digits;
        append(digits, number);
        to.append(least_size > digits.size() ? least_size - digits.size() : 0, '0');
        to += digits;
    }
    // The form that std::format gives a time in nanoseconds.
    static void append(std::string &to, std::chrono::local_time<std::chrono::nanoseconds> time)
    {
        const auto day = std::chrono::floor<std::chrono::days>(time);
        const std::chrono::year_month_day date{day};
        const std::chrono::hh_mm_ss clock{time - day};
        constexpr std::size_t digits_of_a_year = 4, digits_of_a_nanosecond = 9;
        append_with_zeros(to, static_cast<std::size_t>(int{date.year()}), digits_of_a_year);
        append_with_zeros(to += '-', unsigned{date.month()}, 2);
        append_with_zeros(to += '-', unsigned{date.day()}, 2);
        append_with_zeros(to += ' ', static_cast<std::size_t>(clock.hours().count()), 2);
        append_with_zeros(to += ':', static_cast<std::size_t>(clock.minutes().count()), 2);
        append_with_zeros(to += ':', static_cast<std::size_t>(clock.seconds().count()), 2);
        append_with_zeros(to += '.', static_cast<std::size_t>(clock.subseconds().count()), digits_of_a_nanosecond);
    }
    static void append(std::string &to, const value &v, type kind)
    {
        switch (kind) {
        case type::time:
            return append(to, v.clock.local);
        case type::truth:
            to += v.whole.id ? "true" : "false";
            return;
        case type::date_time:
            to += "local ";
            append(to, v.clock.local);
            return;
        case type::period:
            append(to, v.between.start);
            append(to += " to ", v.between.end);
            return;
        case type::number:
            return append(to, v.whole.id);
        case type::text:
            return append(to, v.whole.name);
        case type::texts:
            to += '{';
            for (const std::string &one : v.whole.places) {
                if (!to.ends_with('{'))
                    to += ", ";
                append(to, one);
            }
            to += '}';
            return;
        case type::sensor:
            to += '{';
            for (const type part : {type::number, type::text, type::texts}) {
                if (part != type::number)
                    to += ", ";
                append(to, v, part);
            }
            to += '}';
            return;
        case type::bytes:
            append(to, v.message.size());
            to += " bytes";
            return;
        case type::error:
            to += v.result ? "cbor::errc" : "cbor::errc::";
            to += errors[static_cast<std::size_t>(v.result.ec)];
            return;
        case type::result:
            if (!v.result) {
                append(to, v, type::error);
                to += " at ";
            }
            to += "offset ";
            append(to, v.result.offset);
        }
    }

    void statement()
    {
        const std::size_t start = at;
        const bool is_const = take("const");
        value v{};
        if (take("auto")) {
            const std::string_view name = next();
            expect("=");
            v = expression();
            add(name, std::move(v), is_const);
        } else if (const std::optional<type> kind = type_named(next())) {
            const std::string_view name = next();
            v.kind = *kind;
            if (take("=")) {
                v = expression();
                if (v.kind != *kind)
                    refuse("the value has another type than the variable");
            } else if (take("{")) {
                if (*kind == type::texts || *kind == type::sensor) {
                    at = token;
                    fill(*kind, v.whole);
                } else if (!take("}")) {
                    if (*kind != type::bytes)
                        fill(*kind, v.whole);
                    expect("}");
                }
            } else if (is_const) {
                refuse("a const variable needs a value");
            }
            add(name, std::move(v), is_const);
        } else {
            at = start;
            v = expression();
            result.printed.clear();
            append(result.printed, v, v.kind);
        }
        const std::size_t end = at;
        if (!take(";") && !next().empty()) {
            at = end;
            expect(";");
        }
    }
    void add(std::string_view name, value &&held, bool is_const)
    {
        if (name.empty() || !is_a_letter(name.front()))
            refuse("expected a name");
        if (named(name))
            refuse("this name stands twice");
        variables.push_front({name, std::move(held), is_const});
    }

public:
    explicit program(std::string_view text) : source{text} {}
    outcome run()
    {
        try {
            while (!next().empty()) {
                at = token;
                result.lines_that_ran.push_back(
                    static_cast<std::size_t>(std::ranges::count(source.substr(0, at), '\n')));
                statement();
            }
        } catch (const wrong_use reason) {
            if (reason)
                why = reason;
            result.printed.clear();
            std::size_t end = token;
            while (end < source.size() && (is_a_letter(source[end]) || source.substr(end).starts_with("::")))
                end += source[end] == ':' ? 2 : 1;
            result.error = {token, std::max(end, std::min(token + 1, source.size())), std::move(why)};
        }
        for (const variable &v : variables)
            append_the_items(result.messages, v.held.message);
        return std::move(result);
    }

    // The words that can stand at the end of the source. The first element is the part of the word that is typed.
    static std::vector<std::string> completions(std::string_view source)
    {
        std::size_t start = source.size();
        while (start > 0 && (is_a_letter(source[start - 1]) || source[start - 1] == ':'))
            --start;
        if (source.substr(source.rfind('\n') + 1).contains("//"))
            return {};
        program before{source.substr(0, start)};
        before.run();
        std::string_view typed = source.substr(start);
        std::vector<std::string> all{std::string{typed}};
        const auto offer = [&](std::string_view word, const char *behind = "") {
            const std::size_t scope = word.rfind("::");
            const bool is_the_last_part =
                !typed.contains(':') && scope != word.npos && word.substr(scope + 2).starts_with(typed);
            if (word != typed && (word.starts_with(typed) || is_the_last_part))
                (all.emplace_back(word)) += behind;
        };
        if (before.is_in_a_text) {
            if (before.token == 0 || source[before.token - 1] != '<')
                return {};
            typed = source.substr(before.token + 1);
            all.front() = typed;
            for (const known_path &p : known_paths)
                offer(p.path);
        } else if (before.point) {
            for (const member &m : members)
                if (m.of == *before.point)
                    offer(m.name);
        } else if (!typed.empty()) {
            for (const variable &v : before.variables)
                offer(v.name);
            for (const function &f : functions)
                offer(f.name, f.arguments.starts_with('<') ? "<\"$." : "(");
            offer("const auto");
            for (const name_of_a_type &t : names_of_types)
                offer(t.name);
        }
        return all;
    }
};

inline outcome run(std::string_view source) { return program{source}.run(); }
inline std::vector<std::string> completions(std::string_view source) { return program::completions(source); }

} // namespace interpreter

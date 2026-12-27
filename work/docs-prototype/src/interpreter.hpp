// A minimal interpreter of the examples. It knows variables of the types in `value`, the calls of the library that
// stand in `call`, `if` with a result, and `std::println`. Each call runs the real library.
#pragma once

#include <cbor/doc_end.hpp>
#include <cbor/edn.hpp>
#include <cbor/path.hpp>
#include <cbor/structs.hpp>

#include <algorithm>
#include <boost/pfr.hpp>
#include <charconv>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

struct sensor {
    std::uint32_t id;
    std::string name;
    std::vector<std::string> places;
};

namespace interpreter
{

using bytes = std::vector<std::byte>;
using texts = std::vector<std::string>;
using value = std::variant<bytes, sensor, std::string, std::uint32_t, texts, cbor::decode_result, cbor::encode_result>;

struct wrong_source {
    std::size_t begin;
    std::size_t end;
    std::string why;
};

struct variable {
    value held;
    bool is_const;
};

// One statement that ran: its line, and the count of characters that were printed after it.
struct step {
    std::size_t line;
    std::size_t printed;
};

struct outcome {
    std::string printed;
    std::string messages;
    std::vector<step> steps;
    std::optional<wrong_source> error;
};

template <class T> constexpr std::string_view name_of = "";
template <> inline constexpr std::string_view name_of<bytes> = "std::vector<std::byte>";
template <> inline constexpr std::string_view name_of<texts> = "std::vector<std::string>";
template <> inline constexpr std::string_view name_of<std::string> = "std::string";
template <> inline constexpr std::string_view name_of<std::uint32_t> = "std::uint32_t";
template <> inline constexpr std::string_view name_of<sensor> = "sensor";

// A path is a template argument, so the module holds the paths that it was compiled with.
template <cbor::path_expression... Paths> struct paths {
};
using known_paths = paths<"$.id", "$.name", "$.places", "$.places[0]", "$.places[1]", "$.places[2]">;

class program
{
    std::string_view source;
    std::size_t at = 0;
    std::size_t token = 0;
    std::map<std::string, variable, std::less<>> variables;
    outcome result;

    static bool is_a_letter(char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    }
    // Points at the last word that was read.
    [[noreturn]] void refuse(const std::string &why) const
    {
        std::size_t end = token;
        while (end < source.size() && (is_a_letter(source[end]) || source.substr(end).starts_with("::")))
            end += source[end] == ':' ? 2 : 1;
        throw wrong_source{token, std::max(end, std::min(token + 1, source.size())), why};
    }
    std::string_view rest() const { return source.substr(at); }
    void pass_space()
    {
        while (at < source.size()) {
            if (std::string_view{" \t\r\n"}.contains(source[at]))
                ++at;
            else if (rest().starts_with("//"))
                at = std::min(source.find('\n', at), source.size());
            else
                break;
        }
        token = at;
    }
    bool take(std::string_view text)
    {
        pass_space();
        if (!rest().starts_with(text))
            return false;
        at += text.size();
        return true;
    }
    void expect(std::string_view text)
    {
        const std::size_t behind_the_last = at;
        if (take(text))
            return;
        if (text == ";")
            token = behind_the_last == 0 ? 0 : behind_the_last - 1;
        refuse("expected '" + std::string{text} + "'");
    }
    bool take_word(std::string_view word)
    {
        const std::size_t before = at;
        if (take(word) && (at == source.size() || !is_a_letter(source[at])))
            return true;
        at = before;
        return false;
    }
    std::string name()
    {
        pass_space();
        const std::size_t start = at;
        while (at < source.size() && (is_a_letter(source[at]) || rest().starts_with("::")))
            at += source[at] == ':' ? 2 : 1;
        if (at == start)
            refuse("expected a name");
        return std::string{source.substr(start, at - start)};
    }
    std::string text_literal()
    {
        expect("\"");
        std::string text;
        while (at < source.size() && source[at] != '"' && source[at] != '\n') {
            if (source[at] == '\\') {
                ++at;
                const char c = at < source.size() ? source[at] : '\0';
                if (c != 'n' && c != '"' && c != '\\')
                    refuse("this escape is not known here");
                text += c == 'n' ? '\n' : c;
            } else {
                text += source[at];
            }
            ++at;
        }
        if (at >= source.size() || source[at] != '"')
            refuse("the text has no closing '\"'");
        ++at;
        return text;
    }
    std::uint32_t number()
    {
        pass_space();
        std::uint32_t n = 0;
        const auto [end, ec] = std::from_chars(source.data() + at, source.data() + source.size(), n);
        if (ec == std::errc::result_out_of_range)
            refuse("the number does not fit into std::uint32_t");
        if (ec != std::errc{})
            refuse("expected a number from 0 on");
        at = static_cast<std::size_t>(end - source.data());
        return n;
    }

    template <class T> void fill(T &object)
    {
        if constexpr (std::same_as<T, std::string>) {
            object = text_literal();
        } else if constexpr (std::same_as<T, std::uint32_t>) {
            object = number();
        } else if constexpr (std::same_as<T, texts>) {
            expect("{");
            while (!take("}")) {
                fill(object.emplace_back());
                if (!take(",")) {
                    expect("}");
                    return;
                }
            }
        } else if constexpr (std::same_as<T, sensor>) {
            expect("{");
            bool is_open = !take("}");
            boost::pfr::for_each_field(object, [&](auto &member) {
                if (!is_open)
                    return;
                fill(member);
                if (take(","))
                    is_open = !take("}");
                else {
                    expect("}");
                    is_open = false;
                }
            });
            if (is_open)
                refuse("sensor has only three members");
        } else {
            refuse("this type takes no start value here");
        }
    }

    template <class T> bool declare(bool is_const)
    {
        if (!take_word(name_of<T>))
            return false;
        const std::string called = name();
        T object{};
        pass_space();
        if (rest().starts_with("{") || take("="))
            fill(object);
        else if (is_const)
            refuse("a const variable needs a value");
        expect(";");
        add(called, std::move(object), is_const);
        return true;
    }
    void add(const std::string &called, value held, bool is_const)
    {
        if (!variables.try_emplace(called, std::move(held), is_const).second)
            refuse("the name '" + called + "' stands twice");
    }
    variable &named(const std::string &called)
    {
        const auto found = variables.find(called);
        if (found == variables.end())
            refuse("'" + called + "' is not declared");
        return found->second;
    }
    variable &output()
    {
        const std::string called = name();
        variable &v = named(called);
        if (v.is_const)
            refuse("'" + called + "' is const, and the function writes to it");
        return v;
    }
    const bytes &message()
    {
        const std::string called = name();
        const auto *b = std::get_if<bytes>(&named(called).held);
        if (!b)
            refuse("'" + called + "' is no std::vector<std::byte>");
        return *b;
    }

    template <class F> value with_data(variable &v, F &&function)
    {
        return std::visit(
            [&]<class T>(T &object) -> value {
                if constexpr (std::same_as<T, cbor::decode_result> || std::same_as<T, cbor::encode_result>)
                    refuse("this type does not compile here");
                else
                    return function(object);
            },
            v.held);
    }

    template <cbor::path_expression Path, class T>
    static bool read_one(const std::string &path, const bytes &from, T &to, cbor::decode_result &r)
    {
        if (path != Path.view())
            return false;
        r = cbor::structs::at_path<Path>(from, to);
        return true;
    }
    template <class T, cbor::path_expression... Paths>
    cbor::decode_result read_at(const std::string &path, const bytes &from, T &to, paths<Paths...>)
    {
        cbor::decode_result r{0, cbor::errc::path_not_found};
        if (!(read_one<Paths>(path, from, to, r) || ...))
            refuse("the browser knows only $.id, $.name, $.places and $.places[0] to [2]; a compiler takes every "
                   "path");
        return r;
    }

    value call(const std::string &function)
    {
        if (function == "cbor::structs::encode") {
            expect("(");
            auto *into = std::get_if<bytes>(&output().held);
            if (!into)
                refuse("the first argument is a std::vector<std::byte>");
            expect(",");
            variable given{sensor{}, true};
            const std::size_t before = at;
            if (take_word("sensor") && (pass_space(), rest().starts_with("{"))) {
                fill(std::get<sensor>(given.held));
            } else {
                at = before;
                given = named(name());
            }
            value r = with_data(given, [&](const auto &object) { return cbor::structs::encode(*into, object); });
            expect(")");
            return r;
        }
        if (function == "cbor::structs::decode") {
            expect("(");
            const bytes from = message();
            expect(",");
            value r = with_data(output(), [&](auto &object) { return cbor::structs::decode(from, object); });
            expect(")");
            return r;
        }
        if (function == "cbor::structs::at_path") {
            expect("<");
            const std::string path = text_literal();
            const std::size_t place = token;
            expect(">");
            expect("(");
            const bytes from = message();
            expect(",");
            variable &to = output();
            token = place;
            value r = with_data(to, [&](auto &object) { return read_at(path, from, object, known_paths{}); });
            expect(")");
            return r;
        }
        if (function == "cbor::doc_end") {
            expect("(");
            const cbor::decode_result r = cbor::doc_end(message());
            expect(")");
            return r;
        }
        refuse("'" + function + "' is not known here");
    }

    template <class T> std::string shown(const T &object)
    {
        if constexpr (std::ranges::range<T>)
            if (take(".size()"))
                return std::to_string(object.size());
        if constexpr (std::same_as<T, texts>)
            if (take("[")) {
                const std::uint32_t index = number();
                if (index >= object.size())
                    refuse("the vector has " + std::to_string(object.size()) + " elements");
                expect("]");
                return shown(object[index]);
            }
        if constexpr (std::same_as<T, sensor>) {
            if (take(".")) {
                const std::string member = name();
                std::string text;
                bool is_found = false;
                boost::pfr::for_each_field_with_name(object, [&](std::string_view called, const auto &field) {
                    if (called == member) {
                        is_found = true;
                        text = shown(field);
                    }
                });
                if (!is_found)
                    refuse("sensor has no member '" + member + "'");
                return text;
            }
        } else if constexpr (requires { object.ec; }) {
            if (take(".offset"))
                return std::to_string(object.offset);
            if (take(".ec"))
                return std::to_string(std::to_underlying(object.ec));
        } else if constexpr (std::same_as<T, std::string>) {
            return object;
        } else if constexpr (std::integral<T>) {
            return std::to_string(object);
        }
        refuse("std::println does not take this");
    }
    std::string argument()
    {
        pass_space();
        if (rest().starts_with("\""))
            return text_literal();
        const bool is_an_error = take("std::to_underlying(");
        const variable &v = named(name());
        const std::string text = std::visit([&](const auto &object) { return shown(object); }, v.held);
        if (is_an_error)
            expect(")");
        return text;
    }
    void print()
    {
        expect("(");
        const std::string format = text_literal();
        const std::size_t place = token;
        std::vector<std::string> arguments;
        while (take(","))
            arguments.push_back(argument());
        expect(")");
        expect(";");
        token = place;
        std::size_t used = 0;
        std::string line;
        for (std::size_t i = 0; i < format.size(); ++i) {
            if (format[i] != '{') {
                line += format[i];
                continue;
            }
            if (i + 1 == format.size() || format[i + 1] != '}')
                refuse("std::println takes only {} here");
            if (used == arguments.size())
                refuse("there are more {} than values");
            line += arguments[used++];
            ++i;
        }
        result.printed += line + '\n';
    }

    void pass_a_statement()
    {
        int open = 0;
        for (pass_space(); at < source.size(); pass_space()) {
            if (source[at] == '"') {
                text_literal();
                continue;
            }
            const char c = source[at++];
            open += (c == '{' || c == '(') - (c == '}' || c == ')');
            if (open == 0 && (c == ';' || c == '}'))
                return;
        }
        refuse("the statement has no end");
    }
    // The struct is compiled into the module, so the source shows it and does not change it.
    void check_the_struct()
    {
        if (name() != "sensor")
            refuse("the browser knows only the struct sensor; a compiler takes every struct");
        expect("{");
        const sensor known{};
        boost::pfr::for_each_field_with_name(known, [&]<class T>(std::string_view called, const T &) {
            if (!take_word(name_of<T>) || !take_word(called))
                refuse("the struct is fixed in the browser; change the values in main");
            expect(";");
        });
        if (!take("}"))
            refuse("the struct is fixed in the browser; change the values in main");
        expect(";");
    }
    void branch()
    {
        expect("(");
        const bool is_negated = take("!");
        const variable &v = named(name());
        const bool is_true = std::visit(
            [&]<class T>(const T &object) -> bool {
                if constexpr (requires { object.ec; })
                    return static_cast<bool>(object);
                else
                    refuse("if takes a result here");
            },
            v.held);
        expect(")");
        const bool runs = is_true != is_negated;
        runs ? statement() : pass_a_statement();
        if (take_word("else"))
            runs ? pass_a_statement() : statement();
    }
    bool is_a_step() const
    {
        const std::string_view r = rest();
        return !r.empty() && !r.starts_with("#") && !r.starts_with("{") && !r.starts_with("struct ") &&
               !r.starts_with("int main()");
    }
    void statement()
    {
        pass_space();
        const std::size_t place = result.steps.size();
        const bool is_counted = is_a_step();
        if (is_counted)
            result.steps.push_back(
                {static_cast<std::size_t>(std::ranges::count(source.substr(0, at), '\n')), result.printed.size()});
        if (take("#")) {
            at = std::min(source.find('\n', at), source.size());
        } else if (take_word("struct")) {
            check_the_struct();
        } else if (take("int main()")) {
            pass_space();
            if (!rest().starts_with("{"))
                refuse("expected '{'");
            statement();
        } else if (take("{")) {
            while (!take("}")) {
                if (at == source.size())
                    refuse("expected '}'");
                statement();
            }
        } else if (take_word("if")) {
            branch();
            return;
        } else if (take_word("std::println")) {
            print();
        } else {
            const bool is_const = take_word("const");
            if (take_word("auto")) {
                const std::string called = name();
                expect("=");
                value v = call(name());
                expect(";");
                add(called, std::move(v), is_const);
            } else if (!(declare<bytes>(is_const) || declare<texts>(is_const) || declare<std::string>(is_const) ||
                         declare<std::uint32_t>(is_const) || declare<sensor>(is_const))) {
                call(name());
                expect(";");
            }
        }
        if (is_counted)
            result.steps[place].printed = result.printed.size();
    }
    void show_the_messages()
    {
        for (const auto &[called, v] : variables) {
            const auto *b = std::get_if<bytes>(&v.held);
            if (!b)
                continue;
            for (std::span<const std::byte> left{*b}; !left.empty();) {
                const auto item = cbor::doc_end(left);
                if (!item)
                    break;
                std::string text;
                const auto written = cbor::diagnose(text, left.first(item.offset));
                if (!written)
                    break;
                result.messages += text + '\n';
                left = left.subspan(item.offset);
            }
        }
    }

    template <cbor::path_expression... Paths>
    static std::vector<std::string> paths_that_start_with(std::string_view begun, paths<Paths...>)
    {
        std::vector<std::string> all;
        for (const std::string_view path : {Paths.view()...})
            if (path.starts_with(begun) && path != begun)
                all.emplace_back(path);
        return all;
    }
    template <class T>
    static void add_members(std::vector<std::string> &all, const T &object, std::string_view chain)
    {
        if constexpr (std::same_as<T, sensor>) {
            boost::pfr::for_each_field_with_name(object, [&](std::string_view called, const auto &field) {
                if (chain.empty())
                    all.emplace_back(called);
                else if (chain.substr(1, chain.find_first_of(".[", 1) - 1) == called)
                    add_members(all, field, chain.substr(called.size() + 1));
            });
        } else if constexpr (std::ranges::range<T>) {
            if (chain.empty() || (std::same_as<T, texts> && chain.ends_with(']')))
                all.emplace_back("size()");
        } else if constexpr (requires { object.ec; }) {
            if (chain.empty())
                all.insert(all.end(), {"ec", "offset"});
        }
    }

public:
    explicit program(std::string_view text) : source{text} {}
    outcome run()
    {
        try {
            for (pass_space(); at < source.size(); pass_space())
                statement();
        } catch (const wrong_source &e) {
            result.error = e;
        }
        show_the_messages();
        return std::move(result);
    }

    // The words that can stand at the end of the source. The first element is the part of the word that is typed.
    static std::vector<std::string> completions(std::string_view source)
    {
        constexpr std::string_view start_of_a_path = "at_path<\"";
        if (const std::size_t query = source.rfind(start_of_a_path);
            query != source.npos && !source.substr(query + start_of_a_path.size()).contains('"')) {
            const std::string_view begun = source.substr(query + start_of_a_path.size());
            std::vector<std::string> all = paths_that_start_with(begun, known_paths{});
            all.emplace(all.begin(), begun);
            return all;
        }
        std::size_t start = source.size();
        while (start > 0 && (is_a_letter(source[start - 1]) || source[start - 1] == ':'))
            --start;
        const std::string_view typed = source.substr(start), before = source.substr(0, start);
        const std::string_view line = before.substr(before.rfind('\n') + 1);
        if (std::ranges::count(line, '"') % 2 != 0 || line.contains("//") || line.starts_with("#"))
            return {};
        program first{before};
        first.run();
        std::vector<std::string> all;
        if (before.ends_with(".")) {
            std::size_t begin = start - 1;
            while (begin > 0 &&
                   (is_a_letter(source[begin - 1]) || std::string_view{".[]"}.contains(source[begin - 1])))
                --begin;
            std::string_view chain = source.substr(begin, start - 1 - begin);
            const auto found = first.variables.find(chain.substr(0, chain.find_first_of(".[")));
            if (found == first.variables.end())
                return {};
            chain.remove_prefix(found->first.size());
            std::visit([&](const auto &object) { add_members(all, object, chain); }, found->second.held);
        } else if (typed.empty()) {
            return {};
        } else {
            for (const auto &[called, v] : first.variables)
                all.push_back(called);
            for (const std::string_view known :
                 {"cbor::structs::encode(", "cbor::structs::decode(", "cbor::structs::at_path<\"$.", "cbor::doc_end(",
                  "std::println(\"", "std::to_underlying(", "std::vector<std::byte>", "std::vector<std::string>",
                  "std::string", "std::uint32_t", "sensor", "const auto", "if (", "else"})
                all.emplace_back(known);
        }
        std::erase_if(all, [&](const std::string &c) {
            const std::string_view head = std::string_view{c}.substr(0, c.find_first_of("(<"));
            const std::size_t scope = head.rfind("::");
            const bool is_the_last_part =
                !typed.contains(':') && scope != head.npos && head.substr(scope + 2).starts_with(typed);
            return c == typed || !(c.starts_with(typed) || is_the_last_part);
        });
        all.emplace(all.begin(), typed);
        return all;
    }
};

} // namespace interpreter

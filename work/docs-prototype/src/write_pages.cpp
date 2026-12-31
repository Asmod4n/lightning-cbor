// Writes the web pages and the man pages. The same data goes into both sets of templates. The templates are
// compiled at compile time, so a template that names no member does not compile.
// usage: write_pages <output directory> <directory of the examples> <commit> <date>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mustache/mustache.hpp>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// A word of a source with the classes of its colours.
struct word {
    std::optional<std::string> kind;
    std::string text;
};

// highlight/write_words.mjs ends each field with U+001F or U+001E.
std::vector<word> words_of(std::string_view written)
{
    std::vector<word> words;
    for (const auto record : std::views::split(written, '\x1e')) {
        const std::string_view fields{record};
        const std::size_t end_of_the_kind = fields.find('\x1f');
        if (end_of_the_kind == fields.npos)
            continue;
        const std::string_view kind = fields.substr(0, end_of_the_kind);
        words.push_back({kind.empty() ? std::nullopt : std::optional<std::string>{kind},
                         std::string{fields.substr(end_of_the_kind + 1)}});
    }
    return words;
}

// The words of a page as a terminal gets it: a letter over itself is bold, a letter over '_' is underlined.
std::vector<word> words_on_the_screen(std::string_view printed)
{
    constexpr char backspace = '\b';
    const auto size_of_the_letter = [](std::string_view letters) {
        const auto is_inside_a_letter = [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U; };
        const auto rest = letters.substr(std::min<std::size_t>(1, letters.size()));
        return 1 + static_cast<std::size_t>(std::ranges::find_if_not(rest, is_inside_a_letter) - rest.begin());
    };
    std::vector<word> words;
    while (!printed.empty()) {
        std::string_view letter = printed.substr(0, size_of_the_letter(printed));
        printed.remove_prefix(letter.size());
        std::optional<std::string> kind;
        while (printed.starts_with(backspace)) {
            printed.remove_prefix(1);
            const std::string_view over = printed.substr(0, size_of_the_letter(printed));
            kind = letter == "_" && over != "_" ? "underlined" : "bold";
            letter = over;
            printed.remove_prefix(over.size());
        }
        if (words.empty() || words.back().kind != kind)
            words.push_back({kind, {}});
        words.back().text += letter;
    }
    return words;
}

std::vector<std::string> parts_of(std::string_view name)
{
    constexpr std::string_view scope = "::";
    std::vector<std::string> parts;
    for (std::size_t end = name.find(scope); end != name.npos; end = name.find(scope)) {
        parts.emplace_back(name.substr(0, end + scope.size()));
        name.remove_prefix(end + scope.size());
    }
    parts.emplace_back(name);
    return parts;
}

struct piece {
    bool is_code;
    bool is_argument;
    std::string text;
};
struct text {
    std::vector<piece> pieces;
};
struct part_of_a_declaration {
    std::string text;
    bool is_argument;
};
// An element of the description, an error or an exception.
struct named_text {
    std::string name;
    std::vector<piece> pieces;
    bool is_first = false;
};
struct parameter {
    std::string name;
    bool is_output;
    bool is_of_the_template;
    std::vector<piece> pieces;
};
struct example {
    std::string id;
    std::string of_the_function;
    std::string source;
    // The struct, which stands before each example that has a message.
    std::vector<word> fixed;
    std::vector<word> words;
    std::string printed;
    std::string messages;
    bool has_fixed = !fixed.empty();
    bool has_messages = !messages.empty();
};
struct function {
    std::string id;
    std::string qualified;
    std::string header;
    std::vector<part_of_a_declaration> declaration;
    std::string summary;
    std::vector<parameter> parameters;
    std::vector<named_text> before;
    text returns;
    std::vector<named_text> throws;
    std::vector<named_text> after;
    std::vector<named_text> errors;
    std::string standards;
    std::optional<::example> example;
    std::vector<word> synopsis{};
    // The name in parts that end with "::", so that a small screen breaks it only there.
    std::vector<std::string> parts = parts_of(qualified);
    bool has_throws = !throws.empty();
    bool has_errors = !errors.empty();
};
struct link {
    std::string file;
    std::string label;
    bool is_here;
};
struct frame {
    std::string title;
    std::string description;
    std::string commit;
    // The style sheets stand in each page, so the first answer of the server is the whole page.
    std::string style;
    std::vector<link> navigation;
    // The functions of the group where the reader is.
    std::vector<link> functions;
    bool has_functions = !functions.empty();
};
// The functions of one namespace.
struct group {
    std::string id;
    std::string name;
    std::string summary;
    std::vector<function> functions;
};
struct start_page {
    ::frame frame;
    std::optional<::example> quick;
    // The same struct as a message of cbor::structs and of cbor::schema.
    std::string with_names;
    std::string with_places;
    // The call of the example of cbor::structs::at_path.
    std::vector<word> one_value;
};
struct group_page {
    ::frame frame;
    ::group group;
};
struct function_page {
    ::frame frame;
    ::function function;
};
struct man_view {
    ::frame frame;
    ::function function;
    std::vector<word> wide;
    std::vector<word> narrow;
};
struct functions_page {
    ::frame frame;
    std::vector<function> functions;
};
struct example_page {
    ::frame frame;
    std::optional<::example> example;
};
struct row {
    std::string name;
    bool is_ours;
    std::vector<std::string> cells;
    std::vector<std::string> parts = parts_of(name);
};
struct table {
    std::string id;
    std::string title;
    std::string note;
    std::vector<row> rows;
};
struct benchmarks_page {
    ::frame frame;
    std::vector<table> tables;
    std::vector<std::string> method;
};
struct other {
    std::string qualified;
    bool is_last;
};
struct man_page {
    std::string name;
    std::string date;
    std::string commit;
    ::function function;
    std::vector<other> others;
};

constexpr char web_page[] = {
#embed "../templates/web/page.mustache" suffix(, 0)
};
constexpr char web_header[] = {
#embed "../templates/web/header.mustache" suffix(, 0)
};
constexpr char web_navigation[] = {
#embed "../templates/web/navigation.mustache" suffix(, 0)
};
constexpr char web_footer[] = {
#embed "../templates/web/footer.mustache" suffix(, 0)
};
constexpr char web_group[] = {
#embed "../templates/web/group.mustache" suffix(, 0)
};
constexpr char web_list[] = {
#embed "../templates/web/list.mustache" suffix(, 0)
};
constexpr char web_man[] = {
#embed "../templates/web/man.mustache" suffix(, 0)
};
constexpr char web_word[] = {
#embed "../templates/web/word.mustache" suffix(, 0)
};
constexpr char web_text[] = {
#embed "../templates/web/text.mustache" suffix(, 0)
};
constexpr char web_parameters[] = {
#embed "../templates/web/parameters.mustache" suffix(, 0)
};
constexpr char web_example[] = {
#embed "../templates/web/example.mustache" suffix(, 0)
};
constexpr char web_element[] = {
#embed "../templates/web/element.mustache" suffix(, 0)
};
constexpr char web_cases[] = {
#embed "../templates/web/cases.mustache" suffix(, 0)
};
constexpr char web_index[] = {
#embed "../templates/web/index.mustache" suffix(, 0)
};
constexpr char web_function[] = {
#embed "../templates/web/function.mustache" suffix(, 0)
};
constexpr char web_examples[] = {
#embed "../templates/web/examples.mustache" suffix(, 0)
};
constexpr char web_repl[] = {
#embed "../templates/web/repl.mustache" suffix(, 0)
};
constexpr char web_benchmarks[] = {
#embed "../templates/web/benchmarks.mustache" suffix(, 0)
};
constexpr char man[] = {
#embed "../templates/man/page.mustache" suffix(, 0)
};
constexpr char man_text[] = {
#embed "../templates/man/text.mustache" suffix(, 0)
};

std::string read(const std::filesystem::path &file)
{
    std::ifstream stream{file, std::ios::binary};
    if (!stream)
        throw std::runtime_error("cannot read " + file.string());
    std::string whole{std::istreambuf_iterator<char>{stream}, {}};
    if (whole.ends_with('\n'))
        whole.pop_back();
    return whole;
}

void write(const std::filesystem::path &file, const std::expected<std::string, mustache::Error> &page)
{
    if (!page)
        throw std::runtime_error(file.string() + ": " + std::string{page.error().what});
    std::ofstream{file, std::ios::binary} << *page;
}

template <mustache::fixed_string Body, class Page> auto as_html(const Page &page)
{
    using mustache::static_partial;
    return mustache::render<Body, static_partial<"page", web_page>, static_partial<"header", web_header>,
                            static_partial<"navigation", web_navigation>, static_partial<"footer", web_footer>,
                            static_partial<"text", web_text>, static_partial<"word", web_word>,
                            static_partial<"list", web_list>,
static_partial<"parameters", web_parameters>,
                            static_partial<"example", web_example>, static_partial<"element", web_element>,
                            static_partial<"cases", web_cases>>(page);
}

int main(int, char **arguments)
{
    const std::filesystem::path out = arguments[1], examples = arguments[2];
    const std::string commit = arguments[3], date = arguments[4];
    const std::string style = read(out / "style.css");
    std::vector<function> functions{
#include "../out/functions.inc"
    };
    std::vector<group> groups{
        {"structs", "cbor::structs", "For any CBOR. A struct is a map with the names of its members.", {}},
        {"schema", "cbor::schema", "For two programs that share a struct. Each member has a fixed place.", {}},
        {"cbor", "cbor", "For the bytes of any message, and for the times in a text.", {}}};
    const auto group_of = [&](const function &f) -> group & {
        const std::string scope = f.qualified.substr(0, f.qualified.rfind("::"));
        return *std::ranges::find(groups, scope, &group::name);
    };
    for (function &f : functions) {
        const std::string fixed = f.id.starts_with("schema.") ? "sensor_with_a_tag" : "sensor";
        const bool has_a_message = f.id != "from_chars";
        const std::string source = (has_a_message ? read(out / (fixed + ".declaration")) + '\n' : "") +
                                   read(examples / (f.id + ".inc"));
        f.example = example{f.id, f.qualified, source,
                            words_of(has_a_message ? read(out / (fixed + ".declaration.words")) : ""),
                            words_of(read(out / (f.id + ".example.words"))),
                            read(out / (f.id + ".printed")), read(out / (f.id + ".messages"))};
        f.synopsis = words_of(read(out / (f.id + ".declaration.words")));
        group_of(f).functions.push_back(f);
    }
    // `file` is the page, and `of_the_group` is the group where it stands, or nothing.
    const auto frame_of = [&](const std::string &file, std::string title, std::string description,
                              const group *of_the_group = nullptr) {
        std::vector<link> navigation{{"index.html", "Home", file == "index.html"}}, siblings;
        for (const group &g : groups)
            navigation.push_back({g.id + ".html", g.id, &g == of_the_group});
        navigation.push_back({"examples.html", "All examples", file == "examples.html"});
        navigation.push_back({"repl.html", "Try it", file == "repl.html"});
        navigation.push_back({"benchmarks.html", "Benchmarks", file == "benchmarks.html"});
        if (of_the_group)
            for (const function &f : of_the_group->functions)
                siblings.push_back({f.id + ".html", f.parts.back(), f.id + ".html" == file});
        return frame{std::move(title),      std::move(description), commit,
                     style,                 std::move(navigation),  std::move(siblings)};
    };
    if (std::string_view{arguments[5]} == "man") {
        for (const function &f : functions) {
            man_page page{f.qualified, date, commit, f, {}};
            for (const function &o : functions)
                if (o.id != f.id)
                    page.others.push_back({o.qualified, false});
            std::ranges::sort(page.others, {}, &other::qualified);
            page.others.back().is_last = true;
            std::ranges::stable_partition(page.function.before,
                                          [](const named_text &element) { return element.name == "Effects"; });
            page.function.before.front().is_first = true;
            write(out / "man3" / (f.qualified + ".3"),
                  mustache::render<man, mustache::static_partial<"text", man_text>>(page, "text/troff"));
        }
        return 0;
    }
    const std::filesystem::path site = out / "site";
    write(site / "index.html",
          as_html<web_index>(start_page{
              frame_of("index.html", "lightning-cbor docs", "A C++ library that reads and writes CBOR into your own types."),
              functions[1].example, read(out / "structs.decode.messages"), read(out / "schema.decode.messages"),
              words_of(read(out / "one_value.declaration.words"))}));
    for (const group &g : groups)
        write(site / (g.id + ".html"),
              as_html<web_group>(group_page{frame_of(g.id + ".html", g.name, g.summary, &g), g}));
    write(site / "examples.html",
          as_html<web_examples>(functions_page{
              frame_of("examples.html", "All examples", "Every example of lightning-cbor, with its result."),
              functions}));
    write(site / "repl.html",
          as_html<web_repl>(example_page{
              frame_of("repl.html", "Try it", "A small C++ interpreter that knows lightning-cbor."),
              functions[1].example}));
    frame measured = frame_of("benchmarks.html", "Benchmarks", "How fast each function of lightning-cbor is.");
    measured.style += read(out / "tables.css");
    write(site / "benchmarks.html", as_html<web_benchmarks>(benchmarks_page{std::move(measured),
#include "../out/benchmarks.inc"
                                    }));
    for (const function &f : functions) {
        write(site / (f.id + ".html"),
              as_html<web_function>(function_page{
                  frame_of(f.id + ".html", f.qualified, f.summary, &group_of(f)), f}));
        const std::string screen = (out / "screens" / (f.qualified + ".3")).string();
        frame around = frame_of(f.id + ".html", f.qualified + "(3)", "The man page: " + f.summary, &group_of(f));
        around.style += read(out / "man.css");
        write(site / (f.id + ".3.html"),
              as_html<web_man>(man_view{std::move(around),
                                        f,
                                        words_on_the_screen(read(screen + ".wide")),
                                        words_on_the_screen(read(screen + ".narrow"))}));
    }
}

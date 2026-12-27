// The module of the page. Each call reads the source from `input` and leaves a text in `output`: records that end
// with U+001E, and fields that end with U+001F.
#include "interpreter.hpp"

// The page writes a floating-point number, so the module goes without the tables of std::to_chars, which are 100 KB.
extern "C" __attribute__((import_module("page"), import_name("number"))) int number_of_the_page(double, char *, int);
std::to_chars_result std::to_chars(char *first, char *last, double number, std::chars_format)
{
    return {first + number_of_the_page(number, first, static_cast<int>(last - first)), std::errc{}};
}
// The module has no terminal, so it goes without printf.
void std::__libcpp_verbose_abort(const char *, ...) noexcept { std::abort(); }
extern "C" [[noreturn]] void __abort_message(const char *, ...) { std::abort(); }
extern "C" int fprintf(FILE *, const char *, ...) { return 0; }

static std::string given, answer;

static void add(std::initializer_list<std::string_view> fields)
{
    for (const std::string_view field : fields)
        (answer += field) += '\x1f';
    answer += '\x1e';
}

extern "C" {
[[clang::export_name("input")]] char *input(std::size_t size)
{
    given.resize(size);
    return given.data();
}
[[clang::export_name("output")]] const char *output() { return answer.data(); }
[[clang::export_name("output_size")]] std::size_t output_size() { return answer.size(); }

[[clang::export_name("run")]] void run()
{
    const auto r = interpreter::run(given);
    answer.clear();
    add({"printed", r.printed});
    add({"messages", r.messages});
    for (const std::size_t line : r.lines_that_ran)
        add({"step", std::to_string(line)});
    if (r.error)
        add({"error", std::to_string(r.error->begin), std::to_string(r.error->end), r.error->why});
}
[[clang::export_name("complete")]] void complete()
{
    answer.clear();
    for (const std::string &c : interpreter::completions(given))
        add({c});
}
}

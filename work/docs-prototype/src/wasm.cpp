// The module of the page. Each call reads the source from `input` and leaves a text in `output`: records that end
// with U+001E, and fields that end with U+001F.
#include "interpreter.hpp"
#include "tokens.hpp"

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
    const auto r = interpreter::program{given}.run();
    answer.clear();
    add({"printed", r.printed});
    add({"messages", r.messages});
    for (const auto &s : r.steps)
        add({"step", std::to_string(s.line), std::to_string(s.printed)});
    if (r.error)
        add({"error", std::to_string(r.error->begin), std::to_string(r.error->end), r.error->why});
}
[[clang::export_name("complete")]] void complete()
{
    answer.clear();
    for (const std::string &c : interpreter::program::completions(given))
        add({c});
}
[[clang::export_name("tokens")]] void tokens()
{
    answer.clear();
    for (const token &t : tokens_of(given))
        add({t.kind.value_or(""), t.text});
}
}

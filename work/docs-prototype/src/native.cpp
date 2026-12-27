// Runs the source of the standard input in the interpreter. The argument says what to write: printed, messages or
// complete.
#include "interpreter.hpp"
#include <iostream>
#include <iterator>
int main(int, char **arguments)
{
    const std::string source{std::istreambuf_iterator<char>{std::cin}, {}};
    const std::string_view what = arguments[1];
    if (what == "complete") {
        for (const std::string &c : interpreter::program::completions(source))
            std::cout << '[' << c << "] ";
        std::cout << '\n';
        return 0;
    }
    const auto r = interpreter::program{source}.run();
    std::cout << (what == "messages" ? r.messages : r.printed);
    if (r.error)
        std::cout << "error at \"" << source.substr(r.error->begin, r.error->end - r.error->begin) << "\": " << r.error->why
                  << '\n';
    return r.error ? 1 : 0;
}

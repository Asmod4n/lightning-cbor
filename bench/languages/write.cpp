// Makes the one message of the bench across languages: the dataset of log.hpp, written by cbor::structs as a map
// with the key "logs" and an array of maps with text keys. Prints what every driver checks before its clock starts.
// usage: write <message file>
#include "log.hpp"

#include <cbor/structs.hpp>

#include <fstream>
#include <numeric>
#include <print>

int main(int, char **argv)
{
    const bench::log_lines all = bench::the_logs();
    std::vector<char> bytes;
    cbor::structs::encode(bytes, all);
    std::ofstream{argv[1], std::ios::binary}.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    const std::uint64_t sum_of_sizes = std::accumulate(
        all.logs.begin(), all.logs.end(), std::uint64_t{0},
        [](std::uint64_t sum, const bench::log_line &line) { return sum + line.size; });
    const std::size_t bytes_of_text = std::accumulate(
        all.logs.begin(), all.logs.end(), std::size_t{0}, [](std::size_t sum, const bench::log_line &line) {
            return sum + line.identity.size() + line.userid.size() + line.date.size() + line.request.size();
        });
    std::println("records {} sum_of_sizes {} bytes_of_text {} bytes {}", all.logs.size(), sum_of_sizes, bytes_of_text,
                 bytes.size());
}

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using Value = std::uint32_t;
using Sum = std::uint64_t;
using Clock = std::chrono::steady_clock;
using Samples = std::array<double, 5>;

constexpr std::size_t matrix_side = 4096;
constexpr std::size_t minimum_accesses = 4 * 1024 * 1024;

void fill(std::vector<Value>& data) {
    for (std::size_t i = 0; i < data.size(); ++i) {
        data[i] = static_cast<Value>(1 + i % 251);
    }
}

Sum sequential_sum(const std::vector<Value>& data) {
    return std::accumulate(data.begin(), data.end(), Sum{0});
}

Sum column_sum(const std::vector<Value>& matrix, std::size_t first_row,
               std::size_t last_row, std::size_t first_col, std::size_t last_col) {
    Sum sum = 0;
    for (std::size_t col = first_col; col < last_col; ++col) {
        for (std::size_t row = first_row; row < last_row; ++row) {
            sum += matrix[row * matrix_side + col];
        }
    }
    return sum;
}

template <class Traverse>
Samples measure(std::size_t passes, Sum expected, Traverse traverse) {
    Samples samples{};
    for (double& milliseconds : samples) {
        Sum checksum = traverse();
        // Keep the warm-up and each timed pass separate under optimization.
        asm volatile("" : : "g"(checksum) : "memory");
        const auto start = Clock::now();
        for (std::size_t pass = 0; pass < passes; ++pass) {
            const Sum result = traverse();
            asm volatile("" : : "g"(result) : "memory");
            checksum += result;
        }
        const auto stop = Clock::now();
        if (checksum != expected * (passes + 1)) {
            throw std::runtime_error("Traversal checksum mismatch");
        }
        milliseconds = std::chrono::duration<double, std::milli>(stop - start).count();
    }
    return samples;
}

double median_ms(Samples samples) {
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

double write_samples(std::ostream& out, std::size_t accesses, const Samples& samples) {
    const double median = median_ms(samples);
    out << ',' << accesses << ',' << median << ',' << median * 1e6 / accesses;
    for (double sample : samples) {
        out << ',' << sample;
    }
    return median;
}

void benchmark_memory(std::ostream& out, const std::vector<std::size_t>& sizes_kib,
                      std::size_t stride) {
    out << "size_kib,pattern,accesses,median_ms,ns_per_access,ms_1,ms_2,ms_3,ms_4,ms_5\n";
    std::mt19937 rng(42);
    for (const std::size_t size_kib : sizes_kib) {
        const std::size_t count = size_kib * 1024 / sizeof(Value);
        const std::size_t passes = (minimum_accesses + count - 1) / count;
        std::vector<Value> data(count);
        fill(data);
        std::vector<Value> order(count);
        std::iota(order.begin(), order.end(), Value{0});
        std::shuffle(order.begin(), order.end(), rng);

        const Sum expected = sequential_sum(data);
        const auto record = [&](const char* pattern, const Samples& samples) {
            out << size_kib << ',' << pattern;
            write_samples(out, count * passes, samples);
            out << '\n';
        };

        record("Sequential", measure(passes, expected, [&] { return sequential_sum(data); }));
        record("Random", measure(passes, expected, [&] {
            Sum sum = 0;
            for (Value index : order) {
                sum += data[index];
            }
            return sum;
        }));
        record("Strided", measure(passes, expected, [&] {
            Sum sum = 0;
            for (std::size_t offset = 0; offset < std::min(stride, count); ++offset) {
                for (std::size_t index = offset; index < count; index += stride) {
                    sum += data[index];
                }
            }
            return sum;
        }));

        // Reuse the data storage for one cycle through every index.
        const Value start = order.front();
        for (std::size_t i = 1; i < count; ++i) {
            data[order[i - 1]] = order[i];
        }
        data[order.back()] = start;
        record("Pointer chasing", measure(passes, start, [&] {
            Value index = start;
            for (std::size_t i = 0; i < count; ++i) {
                index = data[index];
            }
            return index;
        }));
    }
}

void benchmark_matrix(std::ostream& out) {
    out << "method,block_side,accesses,median_ms,ns_per_access,ms_1,ms_2,ms_3,ms_4,ms_5,"
           "speedup_vs_column,improvement_pct\n";
    std::vector<Value> matrix(matrix_side * matrix_side);
    fill(matrix);
    const Sum expected = sequential_sum(matrix);
    const Samples row = measure(1, expected, [&] { return sequential_sum(matrix); });
    const Samples column = measure(1, expected, [&] {
        return column_sum(matrix, 0, matrix_side, 0, matrix_side);
    });
    const double baseline = median_ms(column);

    const auto record = [&](const std::string& method, std::size_t block, const Samples& samples) {
        out << method << ',' << block;
        const double median = write_samples(out, matrix.size(), samples);
        out << ',' << baseline / median << ',' << 100 * (baseline - median) / baseline << '\n';
    };

    record("Row-wise", 0, row);
    record("Column-wise", 0, column);
    for (std::size_t block = 16; block <= 1024; block *= 2) {
        record("B" + std::to_string(block), block, measure(1, expected, [&] {
            Sum sum = 0;
            for (std::size_t row = 0; row < matrix_side; row += block) {
                for (std::size_t col = 0; col < matrix_side; col += block) {
                    sum += column_sum(matrix, row, std::min(row + block, matrix_side),
                                     col, std::min(col + block, matrix_side));
                }
            }
            return sum;
        }));
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: experiment CACHE_LINE_BYTES [CACHE_SIZE_KIB ...]\n";
        return 1;
    }
    try {
        const std::size_t line_bytes = std::stoul(argv[1]);
        if (line_bytes == 0 || line_bytes % sizeof(Value) != 0) {
            throw std::runtime_error("Cache line size must be a positive multiple of four");
        }
        std::vector<std::size_t> sizes_kib;
        for (std::size_t size = 16; size <= 64 * 1024; size *= 2) {
            sizes_kib.push_back(size);
        }
        for (int i = 2; i < argc; ++i) {
            const std::size_t size = std::stoul(argv[i]);
            if (size == 0 || size > 8 * 1024 * 1024) {
                throw std::runtime_error("Cache size is outside the supported range");
            }
            const std::size_t margin = std::max<std::size_t>(1, size / 4);
            sizes_kib.insert(sizes_kib.end(), {std::max<std::size_t>(1, size - margin),
                                              size, size + margin});
        }
        std::sort(sizes_kib.begin(), sizes_kib.end());
        sizes_kib.erase(std::unique(sizes_kib.begin(), sizes_kib.end()), sizes_kib.end());

        std::ofstream memory, matrix;
        memory.exceptions(std::ios::failbit | std::ios::badbit);
        matrix.exceptions(std::ios::failbit | std::ios::badbit);
        memory.open("results/memory.csv");
        matrix.open("results/matrix.csv");
        memory << std::fixed << std::setprecision(6);
        matrix << std::fixed << std::setprecision(6);
        benchmark_memory(memory, sizes_kib, line_bytes / sizeof(Value));
        benchmark_matrix(matrix);
        memory.close();
        matrix.close();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

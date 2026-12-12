#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <system_error>

#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>

constexpr std::size_t page_count = 8;
constexpr std::array<std::size_t, 2> workload{2, 6};
constexpr std::array<std::size_t, 1> previous_round{2};
using Samples = std::array<long, 5>;

class Mapping {
public:
    explicit Mapping(std::size_t page_bytes) : bytes(page_count * page_bytes) {
        void* address = mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (address == MAP_FAILED) {
            throw std::system_error(errno, std::generic_category(), "mmap");
        }
        if (madvise(address, bytes, MADV_NOHUGEPAGE) != 0) {
            const int error = errno;
            munmap(address, bytes);
            throw std::system_error(error, std::generic_category(), "MADV_NOHUGEPAGE");
        }
        data = static_cast<unsigned char*>(address);
    }

    Mapping(const Mapping&) = delete;
    Mapping& operator=(const Mapping&) = delete;
    ~Mapping() { munmap(data, bytes); }

    long resident_pages() const {
        std::array<unsigned char, page_count> resident{};
        if (mincore(data, bytes, resident.data()) != 0) {
            throw std::system_error(errno, std::generic_category(), "mincore");
        }
        return std::count_if(resident.begin(), resident.end(),
                             [](unsigned char page) { return (page & 1) != 0; });
    }

    unsigned char* data;

private:
    std::size_t bytes;
};

long minor_faults() {
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        throw std::system_error(errno, std::generic_category(), "getrusage");
    }
    return usage.ru_minflt;
}

template <std::size_t N>
long touch_pages(volatile unsigned char* memory, std::size_t page_bytes,
                 const std::array<std::size_t, N>& pages) {
    const long before = minor_faults();
    for (std::size_t page : pages) {
        memory[page * page_bytes] = 1;
    }
    return minor_faults() - before;
}

long median(Samples samples) {
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

template <std::size_t N>
void run_policy(std::ostream& out, const char* name, std::size_t page_bytes,
                const std::array<std::size_t, N>& prepared) {
    Samples initial{}, preparation{}, execution{}, final{};
    for (std::size_t trial = 0; trial < initial.size(); ++trial) {
        Mapping mapping(page_bytes);
        initial[trial] = mapping.resident_pages();
        preparation[trial] = touch_pages(mapping.data, page_bytes, prepared);
        execution[trial] = touch_pages(mapping.data, page_bytes, workload);
        final[trial] = mapping.resident_pages();
    }
    out << name << ',' << page_bytes << ',' << median(initial) << ','
        << median(preparation) << ',' << median(execution) << ',' << median(final) << '\n';
}

int main() {
    try {
        const long page_bytes = sysconf(_SC_PAGESIZE);
        if (page_bytes <= 0) {
            throw std::runtime_error("Cannot determine the system page size");
        }
        std::ofstream out("results/summary.csv");
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out << "policy,page_size_bytes,initial_resident_pages,preparation_faults,"
               "execution_faults,final_resident_pages\n";

        minor_faults(); // Warm up the counter before the measured writes.
        run_policy(out, "Demand", page_bytes, std::array<std::size_t, 0>{});
        run_policy(out, "Complete", page_bytes, std::array<std::size_t, page_count>{0, 1, 2, 3, 4, 5, 6, 7});
        run_policy(out, "Selective", page_bytes, previous_round);
        out.close();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

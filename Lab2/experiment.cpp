#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>

using Page = std::size_t;
using Pages = std::vector<Page>;
using Clock = std::chrono::steady_clock;

constexpr std::size_t region_bytes = 64 * 1024 * 1024;
constexpr int repetitions = 5;
constexpr int history_rounds = 4;
constexpr int writes_per_page = 4;
using History = std::array<Pages, history_rounds>;

enum class Workload { Sequential, Random, Hotspot, Dynamic };
enum class Policy { Demand, Complete, Selective };

struct Strategy {
    Policy policy;
    const char* name;
    int threshold;
};

constexpr std::array strategies{
    Strategy{Policy::Demand, "Demand", 0},
    Strategy{Policy::Complete, "Complete", 0},
    Strategy{Policy::Selective, "Selective", 25},
    Strategy{Policy::Selective, "Selective", 50},
    Strategy{Policy::Selective, "Selective", 75},
    Strategy{Policy::Selective, "Selective", 100},
};

Pages active_pages(Workload workload, Page total, Page required, int round, std::mt19937& rng) {
    Pages pages(total);
    std::iota(pages.begin(), pages.end(), Page{0});
    if (workload == Workload::Random) {
        std::shuffle(pages.begin(), pages.end(), rng);
    } else if (workload == Workload::Hotspot) {
        const Page hot = std::max<Page>(1, required / 4);
        std::shuffle(pages.begin() + hot, pages.end(), rng);
    } else if (workload == Workload::Dynamic) {
        const Page start = round == history_rounds ? total / 4 : round * (total / 32);
        const Page split = required / 2;
        for (Page i = 0; i < required; ++i) {
            const Page offset = i < split ? i : total / 2 + i - split;
            pages[i] = (start + offset) % total;
        }
    }
    pages.resize(required);
    return pages;
}

Pages access_trace(Workload workload, const Pages& pages) {
    Pages trace;
    trace.reserve(writes_per_page * pages.size());
    if (workload == Workload::Hotspot) {
        const Page hot = std::max<Page>(1, pages.size() / 4);
        trace = pages;
        for (Page i = 0; i < (writes_per_page - 1) * pages.size(); ++i) {
            trace.push_back(pages[i % hot]);
        }
    } else if (workload == Workload::Dynamic) {
        const auto middle = pages.begin() + pages.size() / 2;
        for (int pass = 0; pass < writes_per_page; ++pass) {
            trace.insert(trace.end(), pages.begin(), middle);
        }
        for (int pass = 0; pass < writes_per_page; ++pass) {
            trace.insert(trace.end(), middle, pages.end());
        }
    } else {
        for (int pass = 0; pass < writes_per_page; ++pass) {
            trace.insert(trace.end(), pages.begin(), pages.end());
        }
    }
    return trace;
}

Page predict(const History& history, int threshold, std::vector<int>& votes, Pages& selected) {
    std::fill(votes.begin(), votes.end(), 0);
    for (int round = 0; round < history_rounds; ++round) {
        const int weight = round == history_rounds - 1 ? 2 : 1;
        for (Page page : history[round]) {
            votes[page] += weight;
        }
    }
    Page count = 0;
    for (Page page = 0; page < votes.size(); ++page) {
        if (100 * votes[page] >= threshold * (history_rounds + 1)) {
            selected[count++] = page;
        }
    }
    return count;
}

class Mapping {
public:
    Mapping() {
        void* address = mmap(nullptr, region_bytes, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (address == MAP_FAILED) {
            throw std::system_error(errno, std::generic_category(), "mmap");
        }
        if (madvise(address, region_bytes, MADV_NOHUGEPAGE) != 0) {
            const int error = errno;
            munmap(address, region_bytes);
            throw std::system_error(error, std::generic_category(), "MADV_NOHUGEPAGE");
        }
        data = static_cast<unsigned char*>(address);
    }

    Mapping(const Mapping&) = delete;
    Mapping& operator=(const Mapping&) = delete;

    ~Mapping() { munmap(data, region_bytes); }

    unsigned char* data;
};

struct Residency {
    std::size_t size{}, rss{}, pss{}, dirty{}, huge{}, swap{};
};

Residency mapping_stats(const unsigned char* data) {
    const auto address = reinterpret_cast<std::uintptr_t>(data);
    std::ifstream smaps("/proc/self/smaps");
    Residency stats;
    bool found = false;
    for (std::string line; std::getline(smaps, line);) {
        std::uintptr_t begin, end;
        if (std::sscanf(line.c_str(), "%" SCNxPTR "-%" SCNxPTR, &begin, &end) == 2) {
            if (found) {
                break;
            }
            found = begin == address && end == address + region_bytes;
        } else if (found) {
            char name[32];
            std::size_t kib;
            if (std::sscanf(line.c_str(), "%31s %zu", name, &kib) != 2) {
                continue;
            }
            const std::string key(name);
            if (key == "Size:") stats.size = kib;
            if (key == "Rss:") stats.rss = kib;
            if (key == "Pss:") stats.pss = kib;
            if (key == "Private_Dirty:") stats.dirty = kib;
            if (key == "AnonHugePages:") stats.huge = kib;
            if (key == "Swap:") stats.swap = kib;
        }
    }
    if (stats.size != region_bytes / 1024) {
        throw std::runtime_error("Cannot find the benchmark mapping in /proc/self/smaps");
    }
    return stats;
}

struct Phase {
    double ms{};
    long minor{}, major{};
};

template <class Work>
Phase measure(Work work) {
    rusage before{}, after{};
    if (getrusage(RUSAGE_SELF, &before) != 0) {
        throw std::system_error(errno, std::generic_category(), "getrusage");
    }
    const auto start = Clock::now();
    work();
    const auto stop = Clock::now();
    if (getrusage(RUSAGE_SELF, &after) != 0) {
        throw std::system_error(errno, std::generic_category(), "getrusage");
    }
    return {std::chrono::duration<double, std::milli>(stop - start).count(),
            after.ru_minflt - before.ru_minflt, after.ru_majflt - before.ru_majflt};
}

struct Trial {
    Phase prediction, preparation, execution;
    Residency initial, prepared, final;
    Page prepared_pages{}, true_positives{};
};

Trial run_trial(const Strategy& strategy, Page page_bytes, const History& history,
                const Pages& trace, const std::vector<bool>& used) {
    const Page total = used.size();
    Pages predicted(total);
    std::vector<int> votes(total);
    Mapping mapping;
    volatile unsigned char* memory = mapping.data;
    Trial trial;
    trial.initial = mapping_stats(mapping.data);

    if (strategy.policy == Policy::Selective) {
        trial.prediction = measure([&] {
            trial.prepared_pages = predict(history, strategy.threshold, votes, predicted);
        });
    } else if (strategy.policy == Policy::Complete) {
        trial.prepared_pages = total;
    }

    trial.preparation = measure([&] {
        if (strategy.policy == Policy::Complete) {
            for (Page page = 0; page < total; ++page) {
                memory[page * page_bytes] = 1;
            }
        } else if (strategy.policy == Policy::Selective) {
            for (Page i = 0; i < trial.prepared_pages; ++i) {
                memory[predicted[i] * page_bytes] = 1;
            }
        }
    });
    trial.prepared = mapping_stats(mapping.data);

    trial.execution = measure([&] {
        for (Page page : trace) {
            memory[page * page_bytes] = 1;
        }
    });
    trial.final = mapping_stats(mapping.data);

    for (Page i = 0; i < trial.prepared_pages; ++i) {
        const Page page = strategy.policy == Policy::Complete ? i : predicted[i];
        trial.true_positives += used[page];
    }
    return trial;
}

using Row = std::vector<double>;
constexpr double unavailable = std::numeric_limits<double>::quiet_NaN();
constexpr const char* metric_columns =
    "virtual_kib,required_pages,accesses,prepared_pages,tp_pages,fp_pages,fn_pages,"
    "rss_initial_kib,rss_prepared_kib,rss_final_kib,pss_final_kib,private_dirty_kib,"
    "anon_huge_kib,swap_kib,unused_kib,prediction_ms,preparation_ms,execution_ms,"
    "preparation_minor,execution_minor,total_minor,preparation_major,execution_major,"
    "total_major,fault_reduction_pct,memory_efficiency_pct,precision_pct,recall_pct,total_ms";

Row metrics(const Trial& trial, Page required, Page accesses, Page page_bytes, long demand_faults) {
    const double required_kib = required * page_bytes / 1024.0;
    const double resident = trial.final.rss;
    const double precision = trial.prepared_pages ? 100.0 * trial.true_positives / trial.prepared_pages
                                                  : unavailable;
    return {
        double(trial.final.size), double(required), double(accesses), double(trial.prepared_pages),
        double(trial.true_positives), double(trial.prepared_pages - trial.true_positives),
        double(required - trial.true_positives), double(trial.initial.rss), double(trial.prepared.rss),
        resident, double(trial.final.pss), double(trial.final.dirty), double(trial.final.huge),
        double(trial.final.swap), std::max(0.0, resident - required_kib),
        trial.prediction.ms, trial.preparation.ms, trial.execution.ms,
        double(trial.preparation.minor), double(trial.execution.minor),
        double(trial.preparation.minor + trial.execution.minor),
        double(trial.preparation.major), double(trial.execution.major),
        double(trial.preparation.major + trial.execution.major),
        demand_faults ? 100.0 * (demand_faults - trial.execution.minor) / demand_faults : unavailable,
        resident ? 100.0 * required_kib / resident : unavailable,
        precision, 100.0 * trial.true_positives / required,
        trial.prediction.ms + trial.preparation.ms + trial.execution.ms,
    };
}

void write_row(std::ostream& out, const Row& row) {
    for (double value : row) {
        out << ',';
        if (std::isnan(value)) {
            out << "NaN";
        } else {
            out << value;
        }
    }
    out << '\n';
}

using RepeatedRows = std::array<Row, repetitions>;

Row summarize(const RepeatedRows& rows) {
    Row result;
    for (Page column = 0; column < rows.front().size(); ++column) {
        Row values;
        for (const auto& row : rows) {
            if (!std::isnan(row[column])) {
                values.push_back(row[column]);
            }
        }
        std::sort(values.begin(), values.end());
        const auto count = values.size();
        result.push_back(count ? (values[(count - 1) / 2] + values[count / 2]) / 2 : unavailable);
        if (column + 1 == rows.front().size()) {
            result.push_back(values.front());
            result.push_back(values.back());
        }
    }
    return result;
}

int main() {
    try {
        const long page_size = sysconf(_SC_PAGESIZE);
        if (page_size <= 0 || region_bytes % page_size != 0) {
            throw std::runtime_error("Cannot determine the system base page size");
        }
        const Page total = region_bytes / page_size;
        std::ofstream raw("results/trials.csv"), summary("results/summary.csv");
        raw.exceptions(std::ios::failbit | std::ios::badbit);
        summary.exceptions(std::ios::failbit | std::ios::badbit);
        raw << std::setprecision(10) << "workload,density_pct,policy,threshold_pct,trial,"
            << metric_columns << '\n';
        summary << std::setprecision(10) << "workload,density_pct,policy,threshold_pct,"
                << metric_columns << ",total_ms_min,total_ms_max\n";
        measure([] {}); // Resolve the clock and counter calls before measuring a trial.

        constexpr std::array workload_names{"Sequential", "Random", "Hotspot", "Dynamic"};
        std::mt19937 history_rng(42), evaluation_rng(43);
        for (Page w = 0; w < workload_names.size(); ++w) {
            const auto workload = static_cast<Workload>(w);
            for (int density : {10, 25, 50, 75, 100}) {
                const Page required = total * density / 100;
                std::array<RepeatedRows, strategies.size()> rows;
                for (int repeat = 0; repeat < repetitions; ++repeat) {
                    History history;
                    for (int round = 0; round < history_rounds; ++round) {
                        history[round] = active_pages(workload, total, required, round, history_rng);
                    }
                    const auto pages = active_pages(workload, total, required, history_rounds,
                                                    evaluation_rng);
                    const auto trace = access_trace(workload, pages);
                    std::vector<bool> used(total);
                    for (Page page : pages) {
                        used[page] = true;
                    }

                    std::array<Trial, strategies.size()> trials;
                    for (Page offset = 0; offset < strategies.size(); ++offset) {
                        const Page s = (offset + repeat) % strategies.size();
                        trials[s] = run_trial(strategies[s], page_size, history, trace, used);
                    }
                    for (Page s = 0; s < strategies.size(); ++s) {
                        const auto& strategy = strategies[s];
                        rows[s][repeat] = metrics(trials[s], required, trace.size(), page_size,
                                                   trials.front().execution.minor);
                        raw << workload_names[w] << ',' << density << ',' << strategy.name << ','
                            << strategy.threshold << ',' << repeat + 1;
                        write_row(raw, rows[s][repeat]);
                    }
                }
                for (Page s = 0; s < strategies.size(); ++s) {
                    summary << workload_names[w] << ',' << density << ',' << strategies[s].name
                            << ',' << strategies[s].threshold;
                    write_row(summary, summarize(rows[s]));
                }
            }
        }
        raw.close();
        summary.close();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

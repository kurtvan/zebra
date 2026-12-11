// perf_report: prints a short summary of a --perf-metrics file.
//   perf_report run.jsonl

#include "PerfReport.hpp"

#include <fstream>
#include <iostream>

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cerr << "usage: perf_report METRICS.jsonl\n";
        return 1;
    }

    std::ifstream file(argv[1]);

    if (!file)
    {
        std::cerr << "perf_report: can't read " << argv[1] << "\n";
        return 1;
    }

    const auto samples = gv::perf::ReadSamples(file);

    if (samples.empty())
    {
        std::cerr << "perf_report: no samples in " << argv[1] << "\n";
        return 1;
    }

    gv::perf::WriteReport(samples, std::cout);
    return 0;
}

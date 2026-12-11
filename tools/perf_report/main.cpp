// perf_report: prints a short summary of a --perf-metrics file, and the top stages of a
// --perf-trace file when one is given.
//   perf_report run.jsonl [trace.json]

#include "PerfReport.hpp"

#include <fstream>
#include <iostream>

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cerr << "usage: perf_report METRICS.jsonl [TRACE.json]\n";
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

    if (argc < 3)
        return 0;

    std::ifstream traceFile(argv[2]);
    const auto trace = nlohmann::json::parse(traceFile, nullptr, false);

    if (!trace.is_object())
    {
        std::cerr << "perf_report: can't read the trace " << argv[2] << "\n";
        return 1;
    }

    gv::perf::WriteTopStages(trace, std::cout);
    return 0;
}

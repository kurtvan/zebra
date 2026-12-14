// The Chrome trace writer: metadata events name each process and track, then one complete
// ("X") event per zone, parents before their children so Perfetto nests them, and flow events
// ("s" and "f") for the arrows between zones (an input to the frame that showed it).

#include "common/TraceExport.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>

namespace gv::profiler {

namespace {

constexpr int kCpuProcess = 1;
constexpr int kGpuProcess = 2;

auto ProcessOf(const TrackSnapshot& track) -> int
{
    return track.kind == TrackKind::Gpu ? kGpuProcess : kCpuProcess;
}

/// `text` as a JSON string, quotes included.
auto Quoted(const char* text) -> std::string
{
    std::string quoted = "\"";

    for (const char* c = text; *c != '\0'; ++c)
    {
        const auto byte = static_cast<unsigned char>(*c);
        const bool needsEscape = *c == '"' || *c == '\\';

        if (needsEscape)
            quoted += '\\';

        if (byte < 0x20)
            quoted += ' ';
        else
            quoted += *c;
    }

    return quoted + "\"";
}

/// Microseconds since `originNs`, with nanosecond precision.
auto Microseconds(std::uint64_t ns, std::uint64_t originNs) -> std::string
{
    const std::uint64_t since = ns > originNs ? ns - originNs : 0;
    char text[32];
    std::snprintf(text, sizeof(text), "%llu.%03llu", static_cast<unsigned long long>(since / 1000),
                  static_cast<unsigned long long>(since % 1000));
    return text;
}

/// Writes the events of the trace's list, with a comma between each two.
class EventList
{
public:
    explicit EventList(std::ostream& out)
        : m_out(out)
    {
    }

    /// Starts the next event, returning the stream to write its JSON to.
    auto Next() -> std::ostream&
    {
        m_out << (m_first ? "\n" : ",\n");
        m_first = false;
        return m_out;
    }

private:
    std::ostream& m_out;
    bool m_first{true};
};

void WriteMetadata(EventList& events, int pid, int tid, const char* what, const std::string& arg)
{
    events.Next() << "{\"ph\":\"M\",\"pid\":" << pid << ",\"tid\":" << tid << ",\"name\":\""
                  << what << "\",\"args\":{" << arg << "}}";
}

void WriteProcessNames(EventList& events)
{
    WriteMetadata(events, kCpuProcess, 0, "process_name", "\"name\":\"Zebra CPU\"");
    WriteMetadata(events, kGpuProcess, 0, "process_name", "\"name\":\"Zebra GPU\"");
}

void WriteTrackName(EventList& events, const TrackSnapshot& track)
{
    const int pid = ProcessOf(track);
    const std::string name = "\"name\":" + Quoted(track.name.c_str());
    const std::string order = "\"sort_index\":" + std::to_string(track.id);

    WriteMetadata(events, pid, track.id, "thread_name", name);
    WriteMetadata(events, pid, track.id, "thread_sort_index", order);
}

/// Earlier first; of two that start together, the longer (the parent) first.
auto InTraceOrder(std::vector<ZoneRecord> zones) -> std::vector<ZoneRecord>
{
    std::sort(zones.begin(), zones.end(), [](const ZoneRecord& a, const ZoneRecord& b) {
        if (a.startNs != b.startNs)
            return a.startNs < b.startNs;
        return a.endNs > b.endNs;
    });
    return zones;
}

void WriteZone(EventList& events,
               const TrackSnapshot& track,
               const ZoneRecord& zone,
               std::uint64_t originNs)
{
    const std::uint64_t durationNs = zone.endNs > zone.startNs ? zone.endNs - zone.startNs : 0;
    std::ostream& out = events.Next();

    out << "{\"ph\":\"X\",\"pid\":" << ProcessOf(track) << ",\"tid\":" << track.id
        << ",\"name\":" << Quoted(zone.name) << ",\"ts\":" << Microseconds(zone.startNs, originNs)
        << ",\"dur\":" << Microseconds(durationNs, 0);

    if (zone.detail != nullptr)
        out << ",\"args\":{\"detail\":" << Quoted(zone.detail) << "}";

    out << "}";
}

/// One end of an arrow, bound to the zone it sits in: "s" starts it, "f" finishes it.
void WriteFlowEnd(EventList& events,
                  const TrackSnapshot& track,
                  const ZoneRecord& zone,
                  const char* phase,
                  std::uint64_t id,
                  std::uint64_t originNs)
{
    events.Next() << "{\"ph\":\"" << phase
                  << "\",\"bp\":\"e\",\"cat\":\"latency\",\"name\":" << Quoted(zone.name)
                  << ",\"id\":" << id << ",\"pid\":" << ProcessOf(track) << ",\"tid\":" << track.id
                  << ",\"ts\":" << Microseconds(zone.startNs, originNs) << "}";
}

void WriteFlows(EventList& events,
                const TrackSnapshot& track,
                const ZoneRecord& zone,
                std::uint64_t originNs)
{
    if (zone.flowOut != 0)
        WriteFlowEnd(events, track, zone, "s", zone.flowOut, originNs);

    if (zone.flowIn != 0)
        WriteFlowEnd(events, track, zone, "f", zone.flowIn, originNs);
}

} // namespace

void WriteChromeTrace(const std::vector<TrackSnapshot>& tracks,
                      std::uint64_t originNs,
                      std::ostream& out)
{
    out << "{\"displayTimeUnit\":\"ms\",\"traceEvents\":[";
    EventList events(out);
    WriteProcessNames(events);

    for (const TrackSnapshot& track : tracks)
    {
        WriteTrackName(events, track);

        for (const ZoneRecord& zone : InTraceOrder(track.zones))
        {
            WriteZone(events, track, zone, originNs);
            WriteFlows(events, track, zone, originNs);
        }
    }

    out << "\n]}\n";
}

auto SaveTrace(const std::filesystem::path& file) -> std::string
{
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);

    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out)
        return "Couldn't write the trace to " + file.string() + ".";

    WriteChromeTrace(SnapshotTracks(), TraceStartNs(), out);
    out.close();

    if (!out)
        return "Couldn't finish writing the trace to " + file.string() + ".";

    return {};
}

} // namespace gv::profiler

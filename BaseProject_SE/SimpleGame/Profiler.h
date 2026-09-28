#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <array>
#include <algorithm>
#include <cstring>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

// Main-thread instrumentation, bounded background serialization. Names must be static ASCII literals.
// Timings are inclusive and exclusive CPU wall time, never additive GPU or presentation time.
class Profiler
{
  public:
    using Clock = std::chrono::steady_clock;
    static constexpr size_t Capacity = 256;

    struct Metric
    {
        const char* name = nullptr;
        double inclusiveMs = 0, exclusiveMs = 0, maximumMs = 0, value = 0;
        unsigned long long calls = 0;
    };

    struct Record
    {
        const char* type = "frame";
        unsigned long long frame = 0, dropped = 0;
        double elapsedMs = 0, intervalMs = 0, enqueueMs = 0;
        std::string level = "startup", phase = "loading", metadata;
        unsigned seed = 0;
        size_t used = 0;
        std::array<Metric, Capacity> metrics{};
    };

    static Profiler& Get()
    {
        static Profiler profiler;
        return profiler;
    }

    bool Enabled() const
    {
        return enabled;
    }

    unsigned long long FrameId() const
    {
        return current.frame;
    }

    bool InFrame() const
    {
        return inFrame;
    }

    size_t Register(const char* name)
    {
        for (size_t i = 0; i < namesUsed; ++i)
            if (std::strcmp(names[i], name) == 0)
                return i;
        if (namesUsed == Capacity)
        {
            ++dropped;
            return Capacity;
        }
        names[namesUsed] = name;
        return namesUsed++;
    }

    void Add(size_t id, double inclusive, double exclusive)
    {
        if (!enabled || id >= Capacity)
            return;
        Metric& metric = current.metrics[id];
        metric.name = names[id];
        metric.inclusiveMs += inclusive;
        metric.exclusiveMs += exclusive;
        metric.maximumMs = (std::max)(metric.maximumMs, inclusive);
        ++metric.calls;
        current.used = (std::max)(current.used, id + 1);
    }

    void Count(size_t id, double value)
    {
        if (!enabled || id >= Capacity)
            return;
        Metric& metric = current.metrics[id];
        metric.name = names[id];
        metric.value += value;
        ++metric.calls;
        current.used = (std::max)(current.used, id + 1);
    }

    void Context(const std::string& level, unsigned seed, const char* phase)
    {
        current.level = level;
        current.seed = seed;
        current.phase = phase;
    }

    void BeginFrame()
    {
        if (!enabled)
            return;
        if (current.used)
        {
            current.type = "between_frames";
            Queue(current);
        }
        const auto now = Clock::now();
        const auto level = current.level;
        const auto phase = current.phase;
        const auto seed = current.seed;
        current = Record{};
        current.level = level;
        current.phase = phase;
        current.seed = seed;
        current.frame = ++frameSequence;
        current.intervalMs = hasPrevious ? Milliseconds(now - previous) : 0;
        previous = started = now;
        hasPrevious = inFrame = true;
        if (current.frame % 60 == 0)
        {
            const auto sampleStart = Clock::now();
            PROCESS_MEMORY_COUNTERS_EX memory = {};
            memory.cb = sizeof(memory);
            if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                        sizeof(memory)))
            {
                static const size_t workingSet = Register("memory.working_set_bytes");
                static const size_t privateBytes = Register("memory.private_bytes");
                Count(workingSet, static_cast<double>(memory.WorkingSetSize));
                Count(privateBytes, static_cast<double>(memory.PrivateUsage));
            }
            static const size_t sampler = Register("profiler.memory_sample");
            const double elapsed = Milliseconds(Clock::now() - sampleStart);
            Add(sampler, elapsed, elapsed);
        }
    }

    void EndFrame()
    {
        if (!enabled || !inFrame)
            return;
        current.elapsedMs = Milliseconds(Clock::now() - started);
        current.enqueueMs = lastEnqueueMs;
        current.dropped = dropped.load();
        const auto begin = Clock::now();
        Queue(current);
        lastEnqueueMs = Milliseconds(Clock::now() - begin);
        for (auto& metric : current.metrics)
            metric = Metric{};
        current.used = 0;
        inFrame = false;
    }

    void Metadata(const char* key, const std::string& value)
    {
        if (!enabled)
            return;
        Record record;
        record.type = "metadata";
        record.metadata = "\"" + Escape(key) + "\":\"" + Escape(value) + "\"";
        Queue(record);
    }

    void Gpu(unsigned long long frame, double world, double post, double ui)
    {
        if (!enabled)
            return;
        Record record;
        record.type = "gpu";
        record.frame = frame;
        record.used = 3;
        record.metrics[0].name = "gpu.world_ms";
        record.metrics[0].value = world;
        record.metrics[1].name = "gpu.postprocess_ms";
        record.metrics[1].value = post;
        record.metrics[2].name = "gpu.ui_ms";
        record.metrics[2].value = ui;
        Queue(record);
    }

    static double Milliseconds(Clock::duration duration)
    {
        return std::chrono::duration<double, std::milli>(duration).count();
    }

    ~Profiler()
    {
        if (!enabled)
            return;
        if (current.used)
        {
            current.type = "shutdown";
            Queue(current);
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_one();
        if (writer.joinable())
            writer.join();
    }

  private:
    Profiler()
    {
        char value[8] = {};
        GetEnvironmentVariableA("GAME_PROFILE", value, sizeof(value));
        session = std::to_string(GetCurrentProcessId()) + "-" +
                  std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
        enabled = value[0] != '0';
        if (enabled)
            writer = std::thread(
                [this]
                {
                    Write();
                });
    }

    static std::string Escape(const std::string& text)
    {
        std::string result;
        for (unsigned char c : text)
        {
            if (c == '"' || c == '\\')
            {
                result += '\\';
                result += c;
            }
            else if (c >= 32)
                result += c;
            else
                result += ' ';
        }
        return result;
    }

    void Queue(const Record& record)
    {
        std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
        if (!lock.owns_lock() || queue.size() >= 128)
        {
            ++dropped;
            return;
        }
        queue.push_back(record);
        lock.unlock();
        wake.notify_one();
    }

    void Write()
    {
        wchar_t executable[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, executable, MAX_PATH);
        std::wstring directory(executable);
        directory = directory.substr(0, directory.find_last_of(L"\\/")) + L"\\Profiles";
        CreateDirectoryW(directory.c_str(), nullptr);
        const std::wstring executablePath(executable);
        const auto filename = executablePath.substr(executablePath.find_last_of(L"\\/") + 1);
        directory += L"\\" + filename.substr(0, filename.find_last_of(L'.'));
        CreateDirectoryW(directory.c_str(), nullptr);
        // A bounded four-part ring per executable; no unbounded daily/session files.
        unsigned part = 0;
        std::ofstream output;
        auto open = [&]
        {
            output.close();
            output.clear();
            const auto path = directory + L"\\profile-" + std::to_wstring(part) + L".jsonl";
            output.open(path, std::ios::binary | std::ios::trunc);
            output.imbue(std::locale::classic());
            output << "{\"schema_version\":1,\"type\":\"session\",\"process_id\":" << GetCurrentProcessId()
                   << ",\"session_id\":\"" << session << "\""
                   << ",\"target_frame_ms\":16.666667,\"cpu_scope_semantics\":\"inclusive_and_exclusive_wall_time\","
                      "\"build\":\""
#ifdef _DEBUG
                   << "debug"
#else
                   << "release"
#endif
                   << "\"}\n";
            if (!output)
                OutputDebugStringA("Profiler: profile log could not be opened.\n");
        };
        open();
        double previousWriteMs = 0;
        for (;;)
        {
            Record record;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock,
                          [&]
                          {
                              return stopping || !queue.empty();
                          });
                if (queue.empty() && stopping)
                    break;
                record = std::move(queue.front());
                queue.pop_front();
            }
            const auto begin = Clock::now();
            output << std::setprecision(9) << "{\"schema_version\":1,\"type\":\"" << record.type
                   << "\",\"session_id\":\"" << session << "\",\"frame_id\":" << record.frame << ",\"level_id\":\""
                   << Escape(record.level) << "\",\"seed\":" << record.seed << ",\"phase\":\"" << Escape(record.phase)
                   << "\",\"frame_cpu_wall_ms\":" << record.elapsedMs << ",\"frame_interval_ms\":" << record.intervalMs
                   << ",\"over_budget\":" << (record.elapsedMs > 16.666667 ? "true" : "false")
                   << ",\"profiler_previous_enqueue_ms\":" << record.enqueueMs
                   << ",\"profiler_previous_write_ms\":" << previousWriteMs
                   << ",\"dropped_records_total\":" << record.dropped;
            if (!record.metadata.empty())
                output << ",\"metadata\":{" << record.metadata << '}';
            output << ",\"metrics\":{";
            bool first = true;
            for (size_t i = 0; i < record.used; ++i)
            {
                const auto& metric = record.metrics[i];
                if (!metric.name)
                    continue;
                if (!first)
                    output << ',';
                first = false;
                output << '"' << Escape(metric.name) << "\":{\"calls\":" << metric.calls
                       << ",\"inclusive_ms\":" << metric.inclusiveMs << ",\"exclusive_ms\":" << metric.exclusiveMs
                       << ",\"max_call_ms\":" << metric.maximumMs << ",\"value\":" << metric.value << '}';
            }
            output << "}}\n";
            if (record.frame % 60 == 0)
                output.flush();
            if (!output)
                ++dropped;
            if (output.tellp() >= std::streampos(16 * 1024 * 1024))
            {
                part = (part + 1) % 4;
                open();
            }
            previousWriteMs = Milliseconds(Clock::now() - begin);
        }
        output << "{\"schema_version\":1,\"type\":\"session_end\",\"session_id\":\"" << session
               << "\",\"dropped_records_total\":" << dropped.load() << "}\n";
    }

    std::string session;
    bool enabled = false, inFrame = false, hasPrevious = false;
    bool stopping = false;
    std::array<const char*, Capacity> names{};
    size_t namesUsed = 0;
    unsigned long long frameSequence = 0;
    std::atomic<unsigned long long> dropped{0};
    Record current;
    Clock::time_point started, previous;
    double lastEnqueueMs = 0;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Record> queue;
    std::thread writer;
};

class ProfileScope
{
  public:
    explicit ProfileScope(size_t id) : id(id), active(Profiler::Get().Enabled())
    {
        if (!active)
            return;
        parent = Top();
        Top() = this;
        start = Profiler::Clock::now();
    }

    ~ProfileScope()
    {
        if (!active)
            return;
        const double elapsed = Profiler::Milliseconds(Profiler::Clock::now() - start);
        Top() = parent;
        if (parent)
            parent->children += elapsed;
        Profiler::Get().Add(id, elapsed, (std::max)(0.0, elapsed - children));
    }

    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

  private:
    static ProfileScope*& Top()
    {
        static thread_local ProfileScope* top = nullptr;
        return top;
    }

    size_t id;
    bool active;
    ProfileScope* parent = nullptr;
    Profiler::Clock::time_point start;
    double children = 0;
};

#define PROFILE_JOIN_IMPL(a, b) a##b
#define PROFILE_JOIN(a, b) PROFILE_JOIN_IMPL(a, b)
#define PROFILE_SCOPE(name)                                                                                            \
    static const size_t PROFILE_JOIN(profileId, __LINE__) = Profiler::Get().Register(name);                            \
    ProfileScope PROFILE_JOIN(profileScope, __LINE__)(PROFILE_JOIN(profileId, __LINE__))
#define PROFILE_COUNT(name, value)                                                                                     \
    do                                                                                                                 \
    {                                                                                                                  \
        static const size_t metric = Profiler::Get().Register(name);                                                   \
        Profiler::Get().Count(metric, static_cast<double>(value));                                                     \
    } while (false)

#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace MonitorJson
{
    inline std::string String(const std::string& value)
    {
        std::ostringstream out;
        out << '"';
        for (unsigned char c : value)
        {
            if (c == '"' || c == '\\')
                out << '\\' << c;
            else if (c < 32)
                out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << int(c) << std::dec;
            else
                out << c;
        }
        out << '"';
        return out.str();
    }

    inline std::string Utf8(const std::wstring& value)
    {
        const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), nullptr, 0, nullptr, nullptr);
        std::string result(size, '\0');
        if (size)
            WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), &result[0], size, nullptr, nullptr);
        return result;
    }

    inline long long UnixMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
    }
} // namespace MonitorJson

// One replaceable snapshot, never a queue of historical frames. Worker owns filesystem access only.
class WorldMonitor
{
  public:
    WorldMonitor() : session(std::to_string(GetCurrentProcessId()) + "-" + std::to_string(MonitorJson::UnixMs()))
    {
        worker = std::thread(
            [this]
            {
                Write();
            });
    }

    ~WorldMonitor()
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_one();
        worker.join();
    }

    bool Due()
    {
        const auto now = std::chrono::steady_clock::now();
        if (now < next)
            return false;
        next = now + std::chrono::milliseconds(500);
        return true;
    }

    void Publish(const std::string& worlds, unsigned drawCalls, bool simulationRunning)
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << "{\"schema_version\":1,\"type\":\"world_snapshot\",\"source_id\":\"simple_game\",\"session_id\":"
            << MonitorJson::String(session) << ",\"sequence\":" << ++sequence
            << ",\"captured_at_unix_ms\":" << MonitorJson::UnixMs()
            << ",\"simulation_running\":" << (simulationRunning ? "true" : "false")
            << ",\"draw_call_count\":" << drawCalls << ",\"write_failure_count\":" << failures.load() << ",\"worlds\":["
            << worlds << "]}";
        {
            std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
            if (!lock.owns_lock())
                return;
            pending = out.str();
        }
        wake.notify_one();
    }

  private:
    std::string session, pending;
    unsigned long long sequence = 0;
    std::atomic<unsigned> failures{0};
    std::chrono::steady_clock::time_point next{};
    std::mutex mutex;
    std::condition_variable wake;
    bool stopping = false;
    std::thread worker;

    void Write()
    {
        wchar_t executable[32768] = {};
        GetModuleFileNameW(nullptr, executable, 32768);
        std::wstring directory(executable);
        directory = directory.substr(0, directory.find_last_of(L"\\/")) + L"\\Monitor";
        CreateDirectoryW(directory.c_str(), nullptr);
        const auto path = directory + L"\\world-state.json";
        const auto temporary = directory + L"\\world-state.tmp";
        for (;;)
        {
            std::string snapshot;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock,
                          [this]
                          {
                              return stopping || !pending.empty();
                          });
                if (pending.empty() && stopping)
                    break;
                snapshot.swap(pending);
            }
            bool written = false;
            {
                std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
                output << snapshot;
                output.flush();
                written = bool(output);
            }
            if (!written || !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
            {
                ++failures;
                OutputDebugStringA("World monitor: snapshot write failed.\n");
            }
        }
    }
};

#include "../Profiler.h"
#include <cassert>

int main()
{
    auto& profiler = Profiler::Get();
    assert(profiler.Register("test.counter_count") == profiler.Register("test.counter_count"));
    profiler.Metadata("capture_kind", "profiler_contract_test");
    for (int i = 0; i < 65; ++i)
    {
        profiler.BeginFrame();
        profiler.Context("test_level", 1234, "playing");
        {
            PROFILE_SCOPE("test.parent");
            PROFILE_COUNT("test.counter_count", 7);
            {
                PROFILE_SCOPE("test.child");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        profiler.EndFrame();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

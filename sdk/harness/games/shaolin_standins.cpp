// Stand-ins, in the headless harness, for the parts of the Shaolin Monks app that live on the platform side (native/ on
// Android): the settings panel, audio output settings, keyboard and controller bindings, the focus wait, the GPU
// frame wait and the icon decoder. Nothing here draws, plays or reads input.
//   sdk/harness/build.sh ... -e sdk/harness/games/shaolin_standins.cpp
#include <chrono>
#include <cstdint>
#include <functional>
#include <thread>
#include <vector>

#include "audio/output.h"
#include "core/input.h"
#include "gpu/texture.h"

namespace app {
bool MenuOpen() { return false; }
void DrawUi(double) {}
void PaceFrame() {}
}  // namespace app

namespace audio {
// the mixer pulled every 10 ms by the clock, its output dropped. The game's mixer renders kChannels (6) per frame; the
// harness's own null_audio.cpp has a stereo buffer, which that mixer overruns, so build with -x 'harness/null_audio'
void StartOutput(std::function<void(float*, uint32_t)> render) {
    std::thread([render] {
        std::vector<float> b(size_t(kRate / 100) * kChannels);
        for (;;) {
            render(b.data(), kRate / 100);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }).detach();
}
bool IsSurround() { return false; }
bool IsMono() { return false; }
void SetOutputMode(uint32_t) {}
}  // namespace audio

namespace game {
void WaitWhileUnfocused() {}
}  // namespace game

namespace gpu {
void WaitGpuFrame(uint64_t) {}
void DecodeBlocks(Host, const std::vector<uint8_t>&, uint32_t, uint32_t w, uint32_t h, std::vector<uint8_t>& out) {
    out.assign(size_t(w) * h * 4, 0);
}
}  // namespace gpu

namespace input {
void Keyboard(Pad&) {}
bool KeyboardActive() { return false; }
void LoadBindings() {}
void LoadPadBindings() {}
void SeenPad(const Pad&) {}
}  // namespace input

#include "Engine.h"

namespace gs2
{
    // Phase 1 placeholder: the real engine lands in phase 2.
    struct Engine::Impl
    {
        ParamSources params {};
        TripleBuffer<RoutingTable> routing;
        TripleBuffer<LfoTables> lfoTables;
        TripleBuffer<Telemetry> telemetry;
    };

    Engine::Engine() : impl (std::make_unique<Impl>()) {}
    Engine::~Engine() = default;

    void Engine::setParameterSources (const ParamSources& sources) { impl->params = sources; }
    void Engine::prepare (double, int) {}
    void Engine::reset() {}
    void Engine::beginBlock (const Transport&, int) {}
    void Engine::render (float*, float*, int) {}
    void Engine::endBlock() {}
    void Engine::noteOn (int, int, float) {}
    void Engine::noteOff (int, int, float) {}
    void Engine::pitchBend (int, float) {}
    void Engine::controller (int, int, float) {}
    void Engine::channelPressure (int, float) {}
    void Engine::polyPressure (int, int, float) {}
    void Engine::allNotesOff() {}
    void Engine::allSoundOff() {}
    TripleBuffer<RoutingTable>& Engine::routingInput() noexcept { return impl->routing; }
    TripleBuffer<LfoTables>& Engine::lfoTableInput() noexcept { return impl->lfoTables; }
    TripleBuffer<Telemetry>& Engine::telemetryOutput() noexcept { return impl->telemetry; }
    int Engine::getActiveVoiceCount() const noexcept { return 0; }
} // namespace gs2

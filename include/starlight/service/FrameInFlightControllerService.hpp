#pragma once
#include "starlight/core/WorkerPool.hpp"
#include "starlight/event/FrameComplete.hpp"
#include "starlight/policy/event/ListenForFrameComplete.hpp"
#include "starlight/service/InitParameters.hpp"

#include <star_common/EventBus.hpp>

namespace star::service
{
class FrameInFlightControllerService
{
  public:
    FrameInFlightControllerService();
    FrameInFlightControllerService(const FrameInFlightControllerService &) = delete;
    FrameInFlightControllerService &operator=(const FrameInFlightControllerService &) = delete;
    FrameInFlightControllerService(FrameInFlightControllerService &&other);
    FrameInFlightControllerService &operator=(FrameInFlightControllerService &&other);

    void init();

    void negotiateWorkers(star::core::WorkerPool &pool, job::TaskManager &tm)
    {
    }

    void setInitParameters(star::service::InitParameters &params);

    void shutdown();

    void cleanup(common::EventBus &eventBus);

    void onFrameComplete(const event::FrameComplete &event, bool &keepAlive);

  private:
    /// @brief Frame tracker owned by the DeviceContext; mutated here on FrameComplete.
    common::FrameTracker *m_frameTracker = nullptr;
    star::policy::event::ListenForFrameComplete<FrameInFlightControllerService> m_EOF;

    common::EventBus *m_deviceEventBus = nullptr;

    void initListeners(common::EventBus &eventBus);

    uint8_t incrementNextFrameInFlight(const common::FrameTracker &frameTracker) const noexcept;
};
} // namespace star::service
#include "starlight/service/FrameInFlightControllerService.hpp"

namespace star::service
{
FrameInFlightControllerService::FrameInFlightControllerService() : m_frameTracker(nullptr), m_EOF(*this)
{
}

FrameInFlightControllerService::FrameInFlightControllerService(FrameInFlightControllerService &&other)
    : m_frameTracker{other.m_frameTracker}, m_EOF(*this), m_deviceEventBus{other.m_deviceEventBus}
{
    other.m_frameTracker = nullptr;

    if (m_deviceEventBus != nullptr)
    {
        other.cleanup(*m_deviceEventBus);
        initListeners(*m_deviceEventBus);
    }
}

FrameInFlightControllerService &FrameInFlightControllerService::operator=(FrameInFlightControllerService &&other)
{
    if (this != &other)
    {
        m_frameTracker = other.m_frameTracker;
        m_deviceEventBus = other.m_deviceEventBus;
        other.m_frameTracker = nullptr;

        if (m_deviceEventBus != nullptr)
        {
            other.cleanup(*m_deviceEventBus);
            initListeners(*m_deviceEventBus);
        }
    }

    return *this;
}

void FrameInFlightControllerService::init()
{
    assert(m_deviceEventBus != nullptr);

    initListeners(*m_deviceEventBus);
}

void FrameInFlightControllerService::setInitParameters(star::service::InitParameters &params)
{
    m_deviceEventBus = &params.eventBus;
    m_frameTracker = &params.frameTracker;
}

void FrameInFlightControllerService::onFrameComplete(const event::FrameComplete &event, bool &keepAlive)
{
    assert(m_frameTracker != nullptr && "FrameInFlightControllerService requires the DeviceContext frame tracker");

    // update the previous count of the last frame
    m_frameTracker->triggerIncrementForCurrentFrame();

    const uint8_t nextIndex = incrementNextFrameInFlight(*m_frameTracker);
    m_frameTracker->getCurrent().setFrameInFlightIndex(nextIndex);
    m_frameTracker->getCurrent().setFinalTargetImageIndex(nextIndex);
    keepAlive = true;
}

void FrameInFlightControllerService::shutdown()
{
    assert(m_deviceEventBus != nullptr);

    cleanup(*m_deviceEventBus);
}

void FrameInFlightControllerService::cleanup(common::EventBus &eventBus)
{
    m_EOF.cleanup(eventBus);
}

void FrameInFlightControllerService::initListeners(common::EventBus &eventBus)
{
    m_EOF.init(eventBus);
}

uint8_t FrameInFlightControllerService::incrementNextFrameInFlight(
    const common::FrameTracker &frameTracker) const noexcept
{
    const uint8_t &max = frameTracker.getSetup().getNumFramesInFlight();
    const uint8_t &current = frameTracker.getCurrent().getFrameInFlightIndex();

    return (current + 1) % max;
}
} // namespace star::service
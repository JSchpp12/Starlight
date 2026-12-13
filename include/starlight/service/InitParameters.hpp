#pragma once

#include "starlight/core/CommandSubmitter.hpp"

#include <star_common/FrameTracker.hpp>
#include <star_common/Handle.hpp>

namespace star
{
class ManagerRenderResource;

namespace common
{
class EventBus;
}

namespace core
{
class CommandBus;

namespace device
{
class DeviceContext;
class StarDevice;

namespace manager
{
struct GraphicsContainer;
class ManagerCommandBuffer;
} // namespace manager
} // namespace device
} // namespace core

namespace job
{
class TaskManager;
}

namespace service
{
class TaskSchedulerService;
class IOService;
} // namespace service
} // namespace star

namespace star::service
{
struct InitParameters
{
    core::CommandSubmitter cmdSubmitter;
    Handle &deviceID;
    core::device::StarDevice &device;
    common::EventBus &eventBus;
    core::CommandBus &commandBus;
    job::TaskManager &taskManager;
    TaskSchedulerService *taskScheduler = nullptr;
    core::device::manager::GraphicsContainer &graphicsManagers;
    core::device::manager::ManagerCommandBuffer &commandBufferManager;
    ManagerRenderResource &renderResourceManager;
    common::FrameTracker::Setup flightTrackerSetup;
    IOService *ioService = nullptr;
    core::device::DeviceContext &context;
};
} // namespace star::service
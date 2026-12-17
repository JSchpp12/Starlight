#include "StarCommandBuffer.hpp"

#include <boost/container/small_vector.hpp>
#include <star_common/helper/CastHelpers.hpp>

star::StarCommandBuffer::StarCommandBuffer(vk::Device device, int numBuffersToCreate, const StarCommandPool *parentPool,
                                           const Queue_Type type, bool initFences, bool initSemaphores)
    : m_vulkanDevice(device), m_parentPool(parentPool), m_type(type)
{
    prepRender(device, parentPool, numBuffersToCreate, initFences, initSemaphores);
}

void star::StarCommandBuffer::prepRender(vk::Device vulkanDevice, const StarCommandPool *parentPool,
                                         int numBuffersToCreate, bool initFences, bool initSemaphores)
{
    this->m_waitSemaphores.resize(numBuffersToCreate);
    vk::CommandBufferAllocateInfo allocateInfo = vk::CommandBufferAllocateInfo()
                                                     .setCommandPool(parentPool->getVulkanCommandPool())
                                                     .setLevel(vk::CommandBufferLevel::ePrimary)
                                                     .setCommandBufferCount(static_cast<uint32_t>(numBuffersToCreate));

    this->m_commandBuffers = vulkanDevice.allocateCommandBuffers(allocateInfo);

    if (initFences)
        createFences();

    if (initSemaphores)
        createSemaphores();
}

star::StarCommandBuffer::~StarCommandBuffer()
{
    if (m_commandBuffers.size() > 0)
    {
        cleanupRender(m_vulkanDevice);
    }
}

void star::StarCommandBuffer::cleanupRender(vk::Device &device)
{
    for (auto &fence : this->m_readyFence)
    {
        device.destroyFence(fence);
    }
    m_readyFence.clear();

    for (auto &semaphore : this->m_completeSemaphores)
    {
        device.destroySemaphore(semaphore);
    }
    m_completeSemaphores.clear();

    if (m_commandBuffers.size() > 0)
    {
        device.freeCommandBuffers(this->m_parentPool->getVulkanCommandPool(), this->m_commandBuffers);
    }
    m_commandBuffers.clear();
}

void star::StarCommandBuffer::begin(int buffIndex)
{
    assert(buffIndex < this->m_commandBuffers.size() && "Requested buffer does not exist");

    if (this->m_readyFence.size() > 0)
        wait(buffIndex);

    vk::CommandBufferBeginInfo beginInfo{};
    beginInfo.sType = vk::StructureType::eCommandBufferBeginInfo;

    // flags parameter specifies command buffer use
    // VK_COMMAND_BUFFER_USEAGE_ONE_TIME_SUBMIT_BIT: command buffer m_recorded right after executing it once
    // VK_COMMAND_BUFFER_USEAGE_RENDER_PASS_CONTINUE_BIT: secondary command buffer that will be within a single render
    // pass VK_COMMAND_BUFFER_USEAGE_SIMULTANEOUS_USE_BIT: command buffer can be resubmitted while another instance has
    // already been submitted for execution
    beginInfo.flags = {};

    // only relevant for secondary command buffers -- which state to inherit from the calling primary command buffers
    beginInfo.pInheritanceInfo = nullptr;

    this->m_commandBuffers[buffIndex].begin(beginInfo);

    if (!this->m_commandBuffers[buffIndex])
    {
        throw std::runtime_error("Failed to begin recording command buffer");
    }
}

void star::StarCommandBuffer::begin(const int buffIndex, const vk::CommandBufferBeginInfo &beginInfo)
{
    assert(buffIndex < this->m_commandBuffers.size() && "Requested buffer does not exist");

    if (this->m_readyFence.size() > 0)
        wait(buffIndex);

    this->m_recorded = true;

    // create begin
    this->m_commandBuffers[buffIndex].begin(beginInfo);

    if (!this->m_commandBuffers[buffIndex])
    {
        throw std::runtime_error("Failed to begin recording command buffer");
    }
}

void star::StarCommandBuffer::waitFor(std::vector<vk::Semaphore> semaphores, vk::PipelineStageFlags whereWait)
{
    // check for double record
    for (auto &waits : this->m_waitSemaphores.at(0))
    {
        if (waits.first == semaphores.at(0))
        {
            return;
        }
    }

    for (int i = 0; i < semaphores.size(); i++)
    {
        this->m_waitSemaphores.at(i).push_back(
            std::pair<vk::Semaphore, vk::PipelineStageFlags>(semaphores.at(i), whereWait));
    }
}

void star::StarCommandBuffer::waitFor(StarCommandBuffer &otherBuffer, vk::PipelineStageFlags whereWait)
{
    this->waitFor(otherBuffer.getCompleteSemaphores(), whereWait);
}

void star::StarCommandBuffer::reset(int bufferIndex)
{
    assert(bufferIndex < this->m_commandBuffers.size() && "Requested buffer does not exist");

    // wait for fence before reset
    {
        auto result = this->m_vulkanDevice.waitForFences(this->m_readyFence[bufferIndex], VK_TRUE, UINT64_MAX);
        if (result != vk::Result::eSuccess)
        {
            throw std::runtime_error("Failed to wait for fence");
        }
    }

    // reset vulkan buffers
    this->m_commandBuffers.at(bufferIndex).reset();

    this->m_recorded = false;
}

void star::StarCommandBuffer::abandonRecording(int bufferIndex, bool wasSubmitted)
{
    assert(bufferIndex < this->m_commandBuffers.size() && "Requested buffer does not exist");

    // A submitted buffer's fence will signal; wait for it before discarding. An unsubmitted recording never signals,
    // so waiting on it would hang.
    if (wasSubmitted && bufferIndex < this->m_readyFence.size())
    {
        (void)this->m_vulkanDevice.waitForFences(this->m_readyFence.at(bufferIndex), VK_TRUE, UINT64_MAX);
    }

    this->m_commandBuffers.at(bufferIndex).reset();

    // The pool expects a signaled fence before the next begin() (which waits and then resets it). wait()/begin() leave
    // it unsignaled, so recreate it signaled here.
    if (bufferIndex < this->m_readyFence.size())
    {
        this->m_vulkanDevice.destroyFence(this->m_readyFence[bufferIndex]);

        vk::FenceCreateInfo fenceInfo{};
        fenceInfo.sType = vk::StructureType::eFenceCreateInfo;
        fenceInfo.flags = vk::FenceCreateFlagBits::eSignaled;
        this->m_readyFence[bufferIndex] = this->m_vulkanDevice.createFence(fenceInfo);
    }

    this->m_recorded = false;
}

void star::StarCommandBuffer::submit(int bufferIndex, vk::Queue &targetQueue, std::span<const Data> additionalWaits,
                                     vk::Fence *overrideFence, std::vector<vk::Semaphore> *additionalSignalSemaphores)
{
    boost::container::small_vector<vk::Semaphore, 8> waits;
    boost::container::small_vector<vk::PipelineStageFlags, 8> waitPoints;
    boost::container::small_vector<uint64_t, 8> waitSignalValues;

    bool useTimeline = false;
    for (const Data &wait : additionalWaits)
    {
        waits.push_back(wait.semaphore);
        waitPoints.push_back(wait.waitPoints);
        waitSignalValues.push_back(wait.signaledValue.value_or(0));
        if (wait.signaledValue.has_value())
        {
            useTimeline = true;
        }
    }

    if (this->m_waitSemaphores.at(bufferIndex).size() > 0)
    {
        // there are some semaphores which must be waited on before execution
        for (auto &waitInfos : this->m_waitSemaphores.at(bufferIndex))
        {
            waits.push_back(waitInfos.first);
            waitPoints.push_back(waitInfos.second);
            waitSignalValues.push_back(0); // star command buffers themselves do not use timeline semaphores
        }
    }

    boost::container::small_vector<vk::Semaphore, 8> signalSemaphores;
    if (this->m_completeSemaphores.size() > 0)
    {
        signalSemaphores.push_back(this->m_completeSemaphores.at(bufferIndex));
    }

    if (additionalSignalSemaphores != nullptr)
    {
        for (const auto &semaphore : *additionalSignalSemaphores)
        {
            signalSemaphores.push_back(semaphore);
        }
    }

    uint32_t signalSemaphoreCount = 0;
    if (!star::common::casts::SafeCast<size_t, uint32_t>(signalSemaphores.size(), signalSemaphoreCount))
    {
        throw std::runtime_error("Failed to cast signal semaphore counts");
    }

    uint32_t waitValueCount = 0;
    star::common::casts::SafeCast(waitSignalValues.size(), waitValueCount);

    const vk::TimelineSemaphoreSubmitInfo time = vk::TimelineSemaphoreSubmitInfo()
                                                     .setWaitSemaphoreValueCount(waitValueCount)
                                                     .setWaitSemaphoreValues(waitSignalValues);

    vk::SubmitInfo submitInfo = vk::SubmitInfo()
                                    .setPNext(useTimeline ? &time : nullptr)
                                    .setCommandBufferCount(1)
                                    .setPCommandBuffers(&this->m_commandBuffers.at(bufferIndex))
                                    .setWaitSemaphoreCount(waits.size() > 0 ? waits.size() : 0)
                                    .setPWaitSemaphores(waits.size() > 0 ? waits.data() : nullptr)
                                    .setPWaitDstStageMask(waitPoints.size() > 0 ? waitPoints.data() : nullptr)
                                    .setSignalSemaphoreCount(signalSemaphoreCount)
                                    .setPSignalSemaphores(signalSemaphores.size() > 0 ? signalSemaphores.data() : 0);

    if (overrideFence != nullptr)
    {
        targetQueue.submit(submitInfo, *overrideFence);
    }
    else if (this->m_readyFence.size() > 0)
    {
        targetQueue.submit(submitInfo, this->m_readyFence.at(bufferIndex));
    }
    else
    {
        targetQueue.submit(submitInfo);
    }
}

bool star::StarCommandBuffer::isFenceReady(const int &bufferIndex)
{
    assert(this->m_readyFence.size() > 0 && "No fences created");

    const auto result = this->m_vulkanDevice.getFenceStatus(this->m_readyFence.at(bufferIndex));
    return result == vk::Result::eSuccess;
}

std::vector<vk::Semaphore> &star::StarCommandBuffer::getCompleteSemaphores()
{
    if (this->m_completeSemaphores.size() == 0)
    {
        createSemaphores();
    }

    return this->m_completeSemaphores;
}

void star::StarCommandBuffer::wait(int bufferIndex)
{
    if (this->m_readyFence.size() > 0)
    {
        auto result = this->m_vulkanDevice.waitForFences(this->m_readyFence.at(bufferIndex), VK_TRUE, UINT64_MAX);

        if (result != vk::Result::eSuccess)
        {
            throw std::runtime_error("Failed to wait for fence");
        }

        this->m_vulkanDevice.resetFences(this->m_readyFence[bufferIndex]);
    }
}

void star::StarCommandBuffer::createSemaphores()
{
    this->m_completeSemaphores.resize(this->m_commandBuffers.size());

    vk::SemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = vk::StructureType::eSemaphoreCreateInfo;

    for (size_t i = 0; i < this->m_commandBuffers.size(); i++)
    {
        this->m_completeSemaphores.at(i) = this->m_vulkanDevice.createSemaphore(semaphoreInfo);
    }
}

void star::StarCommandBuffer::createTracking()
{
    createFences();
    createSemaphores();
}

void star::StarCommandBuffer::createFences()
{
    this->m_readyFence.resize(this->m_commandBuffers.size());

    vk::FenceCreateInfo fenceInfo{};
    fenceInfo.sType = vk::StructureType::eFenceCreateInfo;
    fenceInfo.flags = vk::FenceCreateFlagBits::eSignaled;

    for (size_t i = 0; i < this->m_readyFence.size(); i++)
    {
        this->m_readyFence[i] = this->m_vulkanDevice.createFence(fenceInfo);
    }
}

std::vector<vk::CommandBuffer> star::StarCommandBuffer::CreateCommandBuffers(vk::Device &vulkanDevice,
                                                                             vk::CommandPool &commandPool,
                                                                             const uint32_t &numToCreate)
{
    // allocate this from the pool
    vk::CommandBufferAllocateInfo allocateInfo = vk::CommandBufferAllocateInfo()
                                                     .setCommandPool(commandPool)
                                                     .setLevel(vk::CommandBufferLevel::ePrimary)
                                                     .setCommandBufferCount(numToCreate);

    return vulkanDevice.allocateCommandBuffers(allocateInfo);
}
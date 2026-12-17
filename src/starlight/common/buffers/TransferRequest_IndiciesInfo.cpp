#include "TransferRequest_IndicesInfo.hpp"

#include "starlight/core/Exceptions.hpp"
#include "starlight/maker/buffer/MakeBuffer.hpp"

#include <star_common/helper/CastHelpers.hpp>

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::IndicesInfo::createStagingBuffer(
    core::device::StarDevice &device) const
{
    uint32_t numIndices = 0;
    star::common::casts::SafeCast<size_t, uint32_t>(this->m_indices.size(), numIndices);

    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult =
        star::maker::buffer::MakeBuffer(device)
            .setCreateInfo(
                Allocator::AllocationBuilder()
                    .setFlags(VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT)
                    .setUsage(VMA_MEMORY_USAGE_AUTO)
                    .build(),
                vk::BufferCreateInfo()
                    .setSharingMode(vk::SharingMode::eExclusive)
                    .setSize(sizeof(uint32_t) * star::common::casts::size_t_to_unsigned_int(this->m_indices.size()))
                    .setUsage(vk::BufferUsageFlagBits::eTransferSrc),
                "IndicesInfoBuffer_Src")
            .setInstanceCount(star::common::casts::size_t_to_unsigned_int(this->m_indices.size()))
            .setInstanceSize(sizeof(uint32_t))
            .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create staging buffer for indices info: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

void star::TransferRequest::IndicesInfo::writeDataToStageBuffer(StarBuffers::Buffer &buffer) const
{
    void *mapped = nullptr;
    buffer.map(&mapped);

    vk::DeviceSize indSize = sizeof(uint32_t) * this->m_indices.size();
    std::vector<uint32_t> cpInd{this->m_indices};
    buffer.writeToBuffer(cpInd.data(), mapped, indSize);

    buffer.unmap();
}

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::IndicesInfo::createFinal(
    core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const
{
    std::vector<uint32_t> indices = {this->m_graphicsQueueFamilyIndex};
    indices.reserve(transferQueueFamilyIndex.size() + 1);

    for (const auto &index : transferQueueFamilyIndex)
        indices.push_back(index);

    uint32_t numIndices = 0;
    star::common::casts::SafeCast<size_t, uint32_t>(indices.size(), numIndices);

    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult =
        star::maker::buffer::MakeBuffer(device)
            .setCreateInfo(
                Allocator::AllocationBuilder()
                    .setFlags(VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT)
                    .setUsage(VMA_MEMORY_USAGE_AUTO)
                    .build(),
                vk::BufferCreateInfo()
                    .setSharingMode(vk::SharingMode::eConcurrent)
                    .setQueueFamilyIndexCount(indices.size())
                    .setPQueueFamilyIndices(indices.data())
                    .setSize(sizeof(uint32_t) * star::common::casts::size_t_to_unsigned_int(this->m_indices.size()))
                    .setUsage(vk::BufferUsageFlagBits::eTransferDst | vk::BufferUsageFlagBits::eIndexBuffer),
                "IndicesInfoBuffer")
            .setInstanceCount(star::common::casts::size_t_to_unsigned_int(this->m_indices.size()))
            .setInstanceSize(sizeof(uint32_t))
            .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create final buffer for indices info: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

#include "TransferRequest_CompressedTextureFile.hpp"

#include "FileHelpers.hpp"
#include "logging/LoggingFactory.hpp"
#include "starlight/core/Exceptions.hpp"
#include "starlight/maker/buffer/MakeBuffer.hpp"
#include "starlight/maker/texture/MakeTexture.hpp"

#include <star_common/helper/CastHelpers.hpp>

#include <assert.h>

#include <algorithm>
#include <iomanip>
#include <sstream>

std::string star::TransferRequest::CompressedTextureFile::getDebugDescription() const
{
    return m_compressedTexture->getPathToFile();
}

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::CompressedTextureFile::createStagingBuffer(
    core::device::StarDevice &device) const
{
    ktxTexture2 *texture = nullptr;
    this->m_compressedTexture->giveMeTranscodedImage(texture);

    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult =
        star::maker::buffer::MakeBuffer(device)
            .setInstanceCount(1)
            .setInstanceSize(texture->dataSize)
            .setCreateInfo(VmaAllocationCreateInfo{.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
                                                            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT,
                                                   .usage = VMA_MEMORY_USAGE_AUTO},
                           vk::BufferCreateInfo()
                               .setSize(texture->dataSize)
                               .setSharingMode(vk::SharingMode::eExclusive)
                               .setUsage(vk::BufferUsageFlagBits::eTransferSrc),
                           "CompressedTexture_TransferSRCBuffer")
            .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create staging buffer for compressed texture: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

std::unique_ptr<star::StarTextures::Texture> star::TransferRequest::CompressedTextureFile::createFinal(
    core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const
{
    ktxTexture2 *texture = nullptr;
    this->m_compressedTexture->giveMeTranscodedImage(texture);

    {
        std::ostringstream oss;
        oss << "Compressed texture ready for upload: " << m_compressedTexture->getPathToFile() << " ("
            << texture->baseWidth << "x" << texture->baseHeight << ", " << texture->numLevels << " mips, "
            << vk::to_string(static_cast<vk::Format>(texture->vkFormat)) << ", " << std::fixed << std::setprecision(1)
            << (texture->dataSize / (1024.0 * 1024.0)) << " MB)";
        core::logging::debug(oss.str());
    }

    std::vector<uint32_t> indices = std::vector<uint32_t>{uint32_t(this->m_graphicsQueueFamilyIndex)};
    indices.reserve(transferQueueFamilyIndex.size() + 1);
    for (const auto &index : transferQueueFamilyIndex)
        indices.push_back(index);

    if (texture->baseHeight == 0)
    {
        const std::string msg =
            "Transcoded compressed texture has a height which is 0: " + m_compressedTexture->getPathToFile();

        STAR_THROW(msg);
    }

    if (texture->baseWidth == 0)
    {
        const std::string msg =
            "Transcoded compressed texture has a width which is 0: " + m_compressedTexture->getPathToFile();

        STAR_THROW(msg);
    }

    const std::string name = std::filesystem::path(this->m_compressedTexture->getPathToFile()).filename().string();

    star::StarTextures::Texture builtTexture;
    const auto makeResult =
        star::maker::texture::MakeTexture(device)
            .setCreateInfo(
                Allocator::AllocationBuilder()
                    .setFlags(VmaAllocationCreateFlagBits::VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT)
                    .setUsage(VmaMemoryUsage::VMA_MEMORY_USAGE_AUTO)
                    .build(),
                vk::ImageCreateInfo()
                    .setExtent(vk::Extent3D().setWidth(texture->baseWidth).setHeight(texture->baseHeight).setDepth(1))
                    .setQueueFamilyIndexCount(static_cast<uint32_t>(indices.size()))
                    .setPQueueFamilyIndices(indices.data())
                    .setUsage(vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst)
                    .setImageType(vk::ImageType::e2D)
                    .setMipLevels(texture->numLevels)
                    .setArrayLayers(1)
                    .setTiling(vk::ImageTiling::eOptimal)
                    .setInitialLayout(vk::ImageLayout::eUndefined)
                    .setSamples(vk::SampleCountFlagBits::e1)
                    .setSharingMode(vk::SharingMode::eConcurrent),
                name)
            .setBaseFormat(static_cast<vk::Format>(texture->vkFormat))
            .setMipmapLevels(texture->numLevels)
            .addViewInfo(vk::ImageViewCreateInfo()
                             .setViewType(vk::ImageViewType::e2D)
                             .setFormat(static_cast<vk::Format>(texture->vkFormat))
                             .setSubresourceRange(vk::ImageSubresourceRange()
                                                      .setAspectMask(vk::ImageAspectFlagBits::eColor)
                                                      .setBaseArrayLayer(0)
                                                      .setLayerCount(1)
                                                      .setBaseMipLevel(0)
                                                      .setLevelCount(texture->numLevels)))
            .setSamplerInfo(vk::SamplerCreateInfo()
                                .setAnisotropyEnable(true)
                                .setMaxAnisotropy(StarTextures::Texture::SelectAnisotropyLevel(this->m_deviceProperties))
                                .setMagFilter(StarTextures::Texture::SelectTextureFiltering(this->m_deviceProperties))
                                .setMinFilter(StarTextures::Texture::SelectTextureFiltering(this->m_deviceProperties))
                                .setMinFilter(StarTextures::Texture::SelectTextureFiltering(this->m_deviceProperties))
                                .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
                                .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
                                .setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
                                .setBorderColor(vk::BorderColor::eIntOpaqueBlack)
                                .setUnnormalizedCoordinates(VK_FALSE)
                                .setCompareEnable(VK_FALSE)
                                .setCompareOp(vk::CompareOp::eAlways)
                                .setMipmapMode(vk::SamplerMipmapMode::eLinear)
                                .setMipLodBias(0.0f)
                                .setMinLod(0.0f)
                                .setMaxLod(static_cast<float>(texture->numLevels)))
            .make(&builtTexture, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create texture from compressed file: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarTextures::Texture>(std::move(builtTexture));
}

void star::TransferRequest::CompressedTextureFile::copyFromTransferSRCToDST(StarBuffers::Buffer &srcBuffer,
                                                                            StarTextures::Texture &dst,
                                                                            vk::CommandBuffer &commandBuffer) const
{
    ktxTexture2 *texture = nullptr;
    this->m_compressedTexture->giveMeTranscodedImage(texture);

    {
        vk::ImageMemoryBarrier barrier{};
        barrier.sType = vk::StructureType::eImageMemoryBarrier;
        barrier.oldLayout = vk::ImageLayout::eUndefined;
        barrier.newLayout = vk::ImageLayout::eTransferDstOptimal;
        barrier.srcQueueFamilyIndex = vk::QueueFamilyIgnored;
        barrier.dstQueueFamilyIndex = vk::QueueFamilyIgnored;

        barrier.image = dst.getVulkanImage();
        barrier.srcAccessMask = vk::AccessFlagBits::eNone;
        barrier.dstAccessMask = vk::AccessFlagBits::eTransferWrite;

        barrier.subresourceRange.aspectMask = vk::ImageAspectFlagBits::eColor;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = texture->numLevels;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;

        commandBuffer.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe, // which pipeline stages should
                                                                             // occurr before barrier
                                      vk::PipelineStageFlagBits::eTransfer,  // pipeline stage in
                                                                             // which operations will
                                                                             // wait on the barrier
                                      {}, {}, nullptr, barrier);
    }

    std::vector<vk::BufferImageCopy> bufferCopyRegions;

    for (int i = 0; i < texture->numLevels; i++)
    {
        ktx_size_t offset;
        if (ktxTexture_GetImageOffset((ktxTexture *)texture, i, 0, 0, &offset) != ktx_error_code_e::KTX_SUCCESS)
        {
            STAR_THROW("Failed to get image offset into compressed texture");
        }

        // Non-square textures reach the end of the smaller dimension's mip
        // chain before the larger one, so clamp each level to at least 1.
        const uint32_t width{std::max(1u, texture->baseWidth >> i)};
        const uint32_t height{std::max(1u, texture->baseHeight >> i)};

        vk::BufferImageCopy copyRegion{};
        copyRegion.imageSubresource.aspectMask = vk::ImageAspectFlagBits::eColor;
        copyRegion.imageSubresource.mipLevel = i;
        copyRegion.imageSubresource.baseArrayLayer = 0;
        copyRegion.imageSubresource.layerCount = 1;
        copyRegion.imageExtent.width = width;
        copyRegion.imageExtent.height = height;
        copyRegion.imageExtent.depth = 1;
        copyRegion.bufferOffset = offset;

        bufferCopyRegions.push_back(copyRegion);
    }

    commandBuffer.copyBufferToImage(srcBuffer.getVulkanBuffer(), dst.getVulkanImage(),
                                    vk::ImageLayout::eTransferDstOptimal, bufferCopyRegions);

    {
        vk::ImageMemoryBarrier barrier{};
        barrier.sType = vk::StructureType::eImageMemoryBarrier;
        barrier.oldLayout = vk::ImageLayout::eTransferDstOptimal;
        barrier.newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
        barrier.srcQueueFamilyIndex = vk::QueueFamilyIgnored;
        barrier.dstQueueFamilyIndex = vk::QueueFamilyIgnored;

        barrier.image = dst.getVulkanImage();
        barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
        barrier.dstAccessMask = vk::AccessFlagBits::eNone;

        barrier.subresourceRange.aspectMask = vk::ImageAspectFlagBits::eColor;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = texture->numLevels;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;

        commandBuffer.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer,     // which pipeline stages should
                                                                                // occurr before barrier
                                      vk::PipelineStageFlagBits::eBottomOfPipe, // pipeline stage in
                                                                                // which operations will
                                                                                // wait on the barrier
                                      {}, {}, nullptr, barrier);
    }
}

void star::TransferRequest::CompressedTextureFile::writeDataToStageBuffer(StarBuffers::Buffer &buffer) const
{
    void *mapped = nullptr;
    buffer.map(&mapped);

    {
        ktxTexture2 *texture = nullptr;
        this->m_compressedTexture->giveMeTranscodedImage(texture);

        buffer.writeToBuffer(texture->pData, mapped, texture->dataSize);
    }

    buffer.unmap();
}

bool star::TransferRequest::CompressedTextureFile::IsFileCompressedTexture(const std::string &filePath)
{
    return file_helpers::GetFileExtension(filePath) == ".ktx2";
}
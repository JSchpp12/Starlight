#include "starlight/maker/texture/MakeTexture.hpp"

#include "starlight/factory/TextureFactory.hpp"

#include <cassert>
#include <exception>
#include <memory>

namespace star::maker::texture
{
static TextureMakeError::Cause ToCause(StarTextures::TextureFactory::TextureFactoryError::Kind kind)
{
    using Kind = StarTextures::TextureFactory::TextureFactoryError::Kind;

    switch (kind)
    {
    case Kind::unsupported_format:
        return TextureMakeError::Cause::unsupported_format;
    case Kind::out_of_memory:
        return TextureMakeError::Cause::out_of_memory;
    case Kind::device_lost:
        return TextureMakeError::Cause::device_lost;
    case Kind::invalid_config:
    case Kind::unknown:
    default:
        return TextureMakeError::Cause::invalid_config;
    }
}

static const char *Detail(StarTextures::TextureFactory::TextureFactoryError::Kind kind)
{
    using Kind = StarTextures::TextureFactory::TextureFactoryError::Kind;

    switch (kind)
    {
    case Kind::unsupported_format:
        return "The requested texture format or usage is not supported by the device";
    case Kind::out_of_memory:
        return "Failed to allocate memory for texture";
    case Kind::device_lost:
        return "The device was lost while creating the texture";
    case Kind::invalid_config:
        return "Invalid texture configuration";
    case Kind::unknown:
    default:
        return "Unknown error while creating texture";
    }
}

MakeTexture::MakeTexture(core::device::StarDevice &device, const vk::Image &vulkanImage)
    : m_device(device), m_vulkanImage(vulkanImage)
{
}

MakeTexture::MakeTexture(core::device::StarDevice &device) : m_device(device)
{
}

MakeTexture &MakeTexture::setCreateInfo(VmaAllocationCreateInfo nAllocInfo, vk::ImageCreateInfo nCreateInfo,
                                        std::string nAllocationName)
{
    m_createNewAllocationInfo = std::make_optional<StarTextures::Texture::Creators>(
        StarTextures::Texture::Creators(std::move(nCreateInfo), std::move(nAllocInfo), std::move(nAllocationName)));
    return *this;
}

MakeTexture &MakeTexture::addViewInfo(const vk::ImageViewCreateInfo &nCreateInfo)
{
    m_viewInfos.push_back(nCreateInfo);
    return *this;
}

MakeTexture &MakeTexture::setSamplerInfo(const vk::SamplerCreateInfo &nCreateInfo)
{
    m_samplerInfo = nCreateInfo;
    return *this;
}

MakeTexture &MakeTexture::setBaseFormat(const vk::Format &nFormat)
{
    m_format = nFormat;
    return *this;
}

MakeTexture &MakeTexture::setMipmapLevels(uint32_t nLevels)
{
    m_mipmapLevels = nLevels;
    return *this;
}

MakeTexture &MakeTexture::setResolution(vk::Extent3D resolution)
{
    m_overrideResolution = std::make_optional(resolution);

    return *this;
}

MakeTexture &MakeTexture::setDebugName(std::string nDebugName)
{
    m_debugName = std::move(nDebugName);

    return *this;
}

std::expected<StarTextures::Texture, TextureMakeError> MakeTexture::produce()
{
    if (!m_format.has_value())
    {
        return std::unexpected(TextureMakeError{TextureMakeError::Cause::invalid_config,
                                                "Base format must be set before building a texture"});
    }

    if (m_createNewAllocationInfo.has_value() && m_createNewAllocationInfo->createInfo.mipLevels != m_mipmapLevels)
    {
        return std::unexpected(
            TextureMakeError{TextureMakeError::Cause::mip_mismatch,
                             "Image create info mip levels do not match the requested number of mipmap levels"});
    }

    std::expected<StarTextures::Texture, StarTextures::TextureFactory::TextureFactoryError> texture = createTexture();
    if (!texture)
    {
        return std::unexpected(TextureMakeError{ToCause(texture.error().kind), Detail(texture.error().kind)});
    }

    return std::move(*texture);
}

TextureMakeError MakeTexture::mapException(std::exception_ptr exception)
{
    try
    {
        std::rethrow_exception(std::move(exception));
    }
    catch (const vk::OutOfHostMemoryError &e)
    {
        return {TextureMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::OutOfDeviceMemoryError &e)
    {
        return {TextureMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::OutOfPoolMemoryError &e)
    {
        return {TextureMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::MemoryMapFailedError &e)
    {
        return {TextureMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::DeviceLostError &e)
    {
        return {TextureMakeError::Cause::device_lost, e.what()};
    }
    catch (const vk::FormatNotSupportedError &e)
    {
        return {TextureMakeError::Cause::unsupported_format, e.what()};
    }
    catch (const vk::ImageUsageNotSupportedKHRError &e)
    {
        return {TextureMakeError::Cause::unsupported_format, e.what()};
    }
    catch (const std::bad_alloc &)
    {
        return {TextureMakeError::Cause::out_of_memory, "Failed to allocate memory for texture"};
    }
    catch (const std::exception &e)
    {
        return {TextureMakeError::Cause::invalid_config, e.what()};
    }
    catch (...)
    {
        return {TextureMakeError::Cause::invalid_config, "Unknown error while creating texture"};
    }
}

std::expected<StarTextures::Texture, StarTextures::TextureFactory::TextureFactoryError> MakeTexture::
    createTexture() noexcept
{
    assert(m_format.has_value());
    const vk::Format &format = m_format.value();

    if (m_createNewAllocationInfo.has_value())
    {
        const StarTextures::Texture::Creators &creators = m_createNewAllocationInfo.value();

        if (m_samplerInfo.has_value())
        {
            return StarTextures::TextureFactory::CreateAllocatedTexture(m_device, creators, format, m_viewInfos,
                                                                        m_mipmapLevels, m_samplerInfo.value());
        }

        return StarTextures::TextureFactory::CreateAllocatedTexture(m_device, creators, format, m_viewInfos,
                                                                    m_mipmapLevels);
    }

    if (m_vulkanImage.has_value())
    {
        assert(m_overrideResolution.has_value() &&
               "Resolution MUST be provided for externally created/managed texture");

        if (m_samplerInfo.has_value())
        {
            return StarTextures::TextureFactory::CreateTexture(m_device, m_vulkanImage.value(), format, m_viewInfos,
                                                               m_mipmapLevels, m_samplerInfo.value(), m_debugName,
                                                               m_overrideResolution.value());
        }

        return StarTextures::TextureFactory::CreateTexture(m_device, m_vulkanImage.value(), format, m_viewInfos,
                                                           m_mipmapLevels, m_debugName, m_overrideResolution.value());
    }

    return std::unexpected(StarTextures::TextureFactory::TextureFactoryError{
        StarTextures::TextureFactory::TextureFactoryError::Kind::invalid_config});
}
} // namespace star::maker::texture

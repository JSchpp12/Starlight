#pragma once

#include "StarBuffers/Buffer.hpp"
#include "StarDescriptorBuilders.hpp"
#include "StarTextures/Texture.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <star_common/Handle.hpp>
#include <star_common/HandleTypeRegistry.hpp>
#include <vector>

namespace star::core::device::manager
{
class Buffer;
class Image;
} // namespace star::core::device::manager

namespace star
{
class StarShaderInfo
{
  public:
    struct BufferInfo
    {
        BufferInfo(Handle handle, vk::Buffer currentBuffer) : handle(std::move(handle)), currentBuffer(currentBuffer)
        {
        }

        explicit BufferInfo(const StarBuffers::Buffer *buffer) : buffer(buffer)
        {
        }

        explicit BufferInfo(Handle handle) : handle(std::move(handle))
        {
        }

        std::optional<Handle> handle = std::nullopt;
        std::optional<const StarBuffers::Buffer *> buffer = std::nullopt;
        vk::Buffer currentBuffer{VK_NULL_HANDLE};
    };

    struct TextureInfo
    {
        TextureInfo(Handle handle, vk::ImageLayout expectedLayout)
            : handle(std::move(handle)), expectedLayout(expectedLayout)
        {
        }

        TextureInfo(Handle handle, vk::ImageLayout expectedLayout, vk::Format requestedImageViewFormat)
            : handle(std::move(handle)), expectedLayout(expectedLayout),
              requestedImageViewFormat(requestedImageViewFormat)
        {
        }

        TextureInfo(const StarTextures::Texture *texture, vk::ImageLayout expectedLayout)
            : texture(texture), expectedLayout(expectedLayout)
        {
        }

        TextureInfo(const StarTextures::Texture *texture, vk::ImageLayout expectedLayout,
                    vk::Format requestedImageViewFormat)
            : texture(texture), expectedLayout(expectedLayout), requestedImageViewFormat(requestedImageViewFormat)
        {
        }
        TextureInfo(Handle handle, vk::ImageLayout expectedLayout, std::optional<vk::Format> requestedImageViewFormat)
            : handle(std::move(handle)), expectedLayout(expectedLayout),
              requestedImageViewFormat(std::move(requestedImageViewFormat))
        {
        }

        TextureInfo(const StarTextures::Texture *texture, vk::ImageLayout expectedLayout,
                    std::optional<vk::Format> requestedImageViewFormat)
            : texture(texture), expectedLayout(expectedLayout),
              requestedImageViewFormat(std::move(requestedImageViewFormat))
        {
        }

        Handle handle;
        const StarTextures::Texture *texture{nullptr};
        vk::ImageLayout expectedLayout;
        std::optional<vk::Image> currentImage = std::nullopt;
        std::optional<vk::Format> requestedImageViewFormat = std::nullopt;
    };
    struct ShaderInfo
    {
        /// @brief An info with both optionals unset: no resource bound yet. Needed so containers and builders
        /// can default-construct the value before a real binding is set.
        ShaderInfo() = default;

        ShaderInfo(const BufferInfo &bufferInfo) : bufferInfo(bufferInfo)
        {
        }

        ShaderInfo(const TextureInfo &textureInfo) : textureInfo(textureInfo)
        {
        }

        std::optional<BufferInfo> bufferInfo = std::nullopt;
        std::optional<TextureInfo> textureInfo = std::nullopt;
    };

    struct ShaderInfoSet
    {
        /// @brief Resource slots indexed by descriptor binding. Empty = not supplied yet; the descriptor is written
        /// lazily once the slot is filled and the set is built.
        std::vector<std::optional<ShaderInfo>> slots;

        ShaderInfoSet(core::device::StarDevice &device, StarDescriptorPool &pool, StarDescriptorSetLayout &setLayout,
                      core::device::manager::Buffer *bufferManager = nullptr,
                      core::device::manager::Image *imageManager = nullptr)
            : m_device(device), m_pool(pool), m_setLayout(setLayout), m_bufferManager(bufferManager),
              m_imageManager(imageManager)
        {
            const auto &bindings = setLayout.getBindings();
            m_bindingOrder.reserve(bindings.size());
            for (const auto &[binding, descriptor] : bindings)
            {
                (void)descriptor;
                m_bindingOrder.push_back(binding);
            }
            std::sort(m_bindingOrder.begin(), m_bindingOrder.end());

            if (!m_bindingOrder.empty())
                slots.resize(static_cast<size_t>(m_bindingOrder.back()) + 1);
        }

        /// @brief The device buffer manager this set resolves managed-buffer handles through, or nullptr when the
        /// set was built without one.
        /// @details Managed-buffer handles (FrameData::BufferHandle) refer to slots in the device's Buffer
        /// manager. The manager's record storage may reallocate as it grows, so the handles are stored here and
        /// resolved through the manager at descriptor-write time instead of capturing pointers to its records.
        core::device::manager::Buffer *getBufferManager() const
        {
            return m_bufferManager;
        }

        /// @brief The device image manager this set resolves image-manager handles through, or nullptr when the set
        /// was built without one.
        /// @details Same rationale as the buffer manager: image records live in manager-owned storage that may move,
        /// so FrameData::TextureHandle handles are resolved at descriptor-write time.
        core::device::manager::Image *getImageManager() const
        {
            return m_imageManager;
        }

        void setNewResource(size_t index, ShaderInfo newInfo);

        void add(ShaderInfo shaderInfo);

        /// @brief Binding indices declared by this set's layout, ascending.
        const std::vector<uint32_t> &getBindings() const
        {
            return m_bindingOrder;
        }

        /// @brief True when every binding declared by the layout has a resource slot filled.
        [[nodiscard]] bool hasAllRequiredResources() const;

        void buildIndex(const star::Handle &deviceID, size_t index);

        void build(const star::Handle &deviceID);

        vk::DescriptorSet getDescriptorSet(const Handle &deviceID);

        bool getIsBuilt() const
        {
            return this->m_isBuilt;
        }

      private:
        core::device::StarDevice &m_device;
        StarDescriptorPool &m_pool;
        StarDescriptorSetLayout &m_setLayout;
        core::device::manager::Buffer *m_bufferManager = nullptr;
        core::device::manager::Image *m_imageManager = nullptr;
        /// @brief Layout binding indices, ascending; add() fills them in this order.
        std::vector<uint32_t> m_bindingOrder;
        size_t m_nextAddBinding = 0;
        std::vector<size_t> m_pendingBuildIndices;
        bool m_setNeedsRebuild = true;
        bool m_isBuilt = false;
        std::shared_ptr<vk::DescriptorSet> m_descriptorSet = std::shared_ptr<vk::DescriptorSet>();
        std::shared_ptr<StarDescriptorWriter> m_descriptorWriter = std::shared_ptr<StarDescriptorWriter>();

        void rebuildSet();
    };
    class Builder
    {
      public:
        Builder(Handle deviceID, core::device::StarDevice &device, StarDescriptorPool &pool,
                const uint8_t numFramesInFlight, core::device::manager::Buffer *bufferManager = nullptr,
                core::device::manager::Image *imageManager = nullptr)
            : m_deviceID(deviceID), m_device(device), m_pool(pool), m_bufferManager(bufferManager),
              m_imageManager(imageManager), m_sets(numFramesInFlight) {};

        Builder &addSetLayout(std::shared_ptr<StarDescriptorSetLayout> layout)
        {
            this->m_layouts.push_back(layout);
            return *this;
        };

        Builder &startOnFrameIndex(const size_t &frameInFlight)
        {
            assert(frameInFlight < this->m_sets.size() && "Pushed beyond size");
            this->m_activeSet = &this->m_sets[frameInFlight];
            return *this;
        }

        Builder &startSet();

        Builder &add(BufferInfo buffer)
        {
            this->m_activeSet->back()->add(ShaderInfo(std::move(buffer)));
            return *this;
        };

        Builder &add(TextureInfo texture)
        {
            this->m_activeSet->back()->add(ShaderInfo(std::move(texture)));
            return *this;
        }

        std::unique_ptr<StarShaderInfo> build()
        {
            return std::make_unique<StarShaderInfo>(m_deviceID, this->m_device, m_pool, std::move(this->m_layouts),
                                                    std::move(this->m_sets));
        };

        std::vector<std::shared_ptr<StarDescriptorSetLayout>> getCurrentSetLayouts()
        {
            return this->m_layouts;
        };

        StarDescriptorPool &getPool()
        {
            return m_pool;
        }
        /// @brief The device buffer manager passed at construction, or nullptr. Propagate this to derived builders
        /// so managed-buffer handles stay resolvable at descriptor-write time.
        core::device::manager::Buffer *getBufferManager() const
        {
            return m_bufferManager;
        }
        /// @brief The device image manager passed at construction, or nullptr. Propagate this to derived builders
        /// so image-manager handles stay resolvable at descriptor-write time.
        core::device::manager::Image *getImageManager() const
        {
            return m_imageManager;
        }
        core::device::StarDevice &getDevice()
        {
            return m_device;
        }
        star::Handle getDeviceID() const
        {
            return m_deviceID;
        }
        uint8_t getNumFramesInFlight() const
        {
            return static_cast<uint8_t>(m_sets.size());
        }

      private:
        star::Handle m_deviceID;
        core::device::StarDevice &m_device;
        StarDescriptorPool &m_pool;
        core::device::manager::Buffer *m_bufferManager = nullptr;
        core::device::manager::Image *m_imageManager = nullptr;
        std::vector<std::shared_ptr<ShaderInfoSet>> *m_activeSet = nullptr;

        std::vector<std::shared_ptr<star::StarDescriptorSetLayout>> m_layouts =
            std::vector<std::shared_ptr<StarDescriptorSetLayout>>();
        std::vector<std::vector<std::shared_ptr<ShaderInfoSet>>> m_sets =
            std::vector<std::vector<std::shared_ptr<ShaderInfoSet>>>();
    };

    StarShaderInfo(Handle deviceID, core::device::StarDevice &device, StarDescriptorPool &pool,
                   std::vector<std::shared_ptr<StarDescriptorSetLayout>> layouts,
                   std::vector<std::vector<std::shared_ptr<ShaderInfoSet>>> shaderInfoSets)
        : m_deviceID(deviceID), m_layouts(std::move(layouts)), m_shaderInfoSets(std::move(shaderInfoSets)) {};

    bool isReady(uint8_t frameInFlight);

    void setNewResource(size_t setIndex, size_t bindingIndex, TextureInfo texture,
                        std::optional<size_t> frameInFlightIndex = std::nullopt);

    void setNewResource(size_t setIndex, size_t bindingIndex, BufferInfo buffer,
                        std::optional<size_t> frameInFlightIndex = std::nullopt);

    std::vector<vk::DescriptorSetLayout> getDescriptorSetLayouts();

    size_t getNumDescriptorSets(uint8_t frameInFlight) const noexcept;

    void getDescriptors(uint8_t frameInFlight, vk::DescriptorSet *data, size_t &numWritten) noexcept;

    void cleanupRender(core::device::StarDevice &device);

    std::vector<std::vector<std::shared_ptr<ShaderInfoSet>>> &getShaderInfoSets()
    {
        return m_shaderInfoSets;
    }

    /// @brief Check whether set setIndex of this StarShaderInfo is layout-compatible
    /// with set otherSetIndex of other. Two sets are compatible when they have
    /// the same number of bindings and each binding index has the same descriptor
    /// type (see StarDescriptorSetLayout::isCompatibleWith).
    /// @param setIndex
    /// @param other
    /// @param otherSetIndex
    /// @return
    bool isSetLayoutCompatible(size_t setIndex, const StarShaderInfo &other, size_t otherSetIndex) const;

    /// @brief The first pipeline descriptor-set number this StarShaderInfo's sets occupy when bound into a pipeline
    /// layout.
    /// @return
    uint32_t getBaseSet() const
    {
        return m_baseSet;
    }
    void setBaseSet(uint32_t baseSet)
    {
        m_baseSet = baseSet;
    }

  private:
    star::Handle m_deviceID;
    uint32_t m_baseSet{0};
    std::vector<std::shared_ptr<StarDescriptorSetLayout>> m_layouts;
    std::vector<std::vector<std::shared_ptr<ShaderInfoSet>>> m_shaderInfoSets;
};
} // namespace star
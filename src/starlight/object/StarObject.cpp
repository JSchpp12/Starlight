#include "starlight/object/StarObject.hpp"

#include "ManagerController_RenderResource_InstanceModelInfo.hpp"
#include "ManagerController_RenderResource_InstanceNormalInfo.hpp"
#include "TransferRequest_IndicesInfo.hpp"
#include "TransferRequest_VertInfo.hpp"
#include "core/device/DeviceContext.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "core/helper/queue/QueueHelpers.hpp"
#include "device/managers/Material.hpp"
#include "starlight/command/material/MakeMaterial.hpp"
#include "starlight/command/pipeline/CreatePipeline.hpp"
#include "starlight/core/transfer/RegisterTransferWait.hpp"
#include "wrappers/graphics/policies/SubmitDescriptorRequestsPolicy.hpp"

#include "common/helpers/GeometryHelpers.hpp"
#include <glm/glm.hpp>

#include <algorithm>
#include <memory>

std::unique_ptr<star::StarDescriptorSetLayout> star::StarObject::instanceDescriptorLayout =
    std::unique_ptr<star::StarDescriptorSetLayout>();
vk::PipelineLayout star::StarObject::extrusionPipelineLayout = vk::PipelineLayout{};
std::unique_ptr<star::Handle> star::StarObject::tri_normalExtrusionPipeline = std::unique_ptr<star::Handle>();
std::unique_ptr<star::Handle> star::StarObject::triAdj_normalExtrusionPipeline = std::unique_ptr<star::Handle>();
std::unique_ptr<star::StarDescriptorSetLayout> star::StarObject::boundDescriptorLayout =
    std::unique_ptr<star::StarDescriptorSetLayout>();
vk::PipelineLayout star::StarObject::boundPipelineLayout = vk::PipelineLayout{};
std::unique_ptr<star::Handle> star::StarObject::boundBoxPipeline = std::unique_ptr<star::Handle>();

void star::StarObject::initSharedResources(core::device::DeviceContext &device, vk::Extent2D swapChainExtent,
                                           int numSwapChainImages, StarDescriptorSetLayout &globalDescriptors,
                                           core::renderer::RenderingTargetInfo renderingInfo)
{
    // std::string mediaPath = star::ConfigFile::getSetting(star::Config_Settings::mediadirectory);

    // instanceDescriptorLayout = StarDescriptorSetLayout::Builder(device.getDevice())
    //                                .addBinding(0, vk::DescriptorType::eUniformBuffer,
    //                                vk::ShaderStageFlagBits::eVertex) .addBinding(1,
    //                                vk::DescriptorType::eUniformBuffer, vk::ShaderStageFlagBits::eVertex) .build();

    // // this must match the descriptors for the StarObjectInstance
    // {
    //     std::vector<vk::DescriptorSetLayout> globalLayouts{globalDescriptors.getDescriptorSetLayout(),
    //                                                        instanceDescriptorLayout->getDescriptorSetLayout()};

    //     vk::PipelineLayoutCreateInfo pipelineLayoutInfo{};
    //     pipelineLayoutInfo.sType = vk::StructureType::ePipelineLayoutCreateInfo;
    //     pipelineLayoutInfo.setLayoutCount = globalLayouts.size();
    //     pipelineLayoutInfo.pSetLayouts = globalLayouts.data();
    //     pipelineLayoutInfo.pPushConstantRanges = nullptr;
    //     pipelineLayoutInfo.pushConstantRangeCount = 0;
    //     extrusionPipelineLayout = device.getDevice().getVulkanDevice().createPipelineLayout(pipelineLayoutInfo);
    // }
    // {
    //     std::string vertPath = mediaPath + "/shaders/extrudeNormals/extrudeNormals.vert";
    //     std::string fragPath = mediaPath + "/shaders/extrudeNormals/extrudeNormals.frag";

    //     StarShader vert = StarShader(vertPath, Shader_Stage::vertex);
    //     StarShader frag = StarShader(fragPath, Shader_Stage::fragment);

    //     // StarGraphicsPipeline::PipelineConfigSettings settings;
    //     // StarGraphicsPipeline::defaultPipelineConfigInfo(settings, swapChainExtent, extrusionPipelineLayout,
    //     //                                                 renderingInfo);
    //     {
    //         std::string geomPath = mediaPath + "shaders/extrudeNormals/extrudeNormals_triangle.geom";
    //         StarShader geom = StarShader(geomPath, Shader_Stage::geometry);

    //         // StarObject::tri_normalExtrusionPipeline = std::make_unique<StarGraphicsPipeline>(vert, frag, geom);
    //         StarObject::tri_normalExtrusionPipeline = std::make_unique<Handle>(device.getShaderManager(
    //             core::device::manager::PipelineRequest(swapChainExtent,renderingInfo,
    //                 StarPipeline(StarPipeline::GraphicsPipelineConfigSettings(), extrusionPipelineLayout,
    //             std::vector<Handle>{})
    //         ))
    //         StarObject::tri_normalExtrusionPipeline->init(device, extrusionPipelineLayout);
    //     }
    //     {
    //         settings.inputAssemblyInfo.topology = vk::PrimitiveTopology::eTriangleListWithAdjacency;

    //         std::string geomPath = mediaPath + "shaders/extrudeNormals/extrudeNormals_triangleAdj.geom";
    //         StarShader geom = StarShader(geomPath, Shader_Stage::geometry);

    //         StarObject::triAdj_normalExtrusionPipeline = std::make_unique<StarGraphicsPipeline>(vert, frag, geom);
    //         StarObject::triAdj_normalExtrusionPipeline->init(device, extrusionPipelineLayout);
    //     }
    // }

    // boundDescriptorLayout = StarDescriptorSetLayout::Builder(device.getDevice())
    //                             .addBinding(0, vk::DescriptorType::eUniformBuffer, vk::ShaderStageFlagBits::eVertex)
    //                             .build();

    // {
    //     std::vector<vk::DescriptorSetLayout> globalLayouts{globalDescriptors.getDescriptorSetLayout(),
    //                                                        boundDescriptorLayout->getDescriptorSetLayout()};

    //     vk::PipelineLayoutCreateInfo pipelineLayoutInfo{};
    //     pipelineLayoutInfo.sType = vk::StructureType::ePipelineLayoutCreateInfo;
    //     pipelineLayoutInfo.setLayoutCount = globalLayouts.size();
    //     pipelineLayoutInfo.pSetLayouts = globalLayouts.data();
    //     pipelineLayoutInfo.pPushConstantRanges = nullptr;
    //     pipelineLayoutInfo.pushConstantRangeCount = 0;
    //     boundPipelineLayout = device.getDevice().getVulkanDevice().createPipelineLayout(pipelineLayoutInfo);

    //     StarGraphicsPipeline::PipelineConfigSettings settings;
    //     StarGraphicsPipeline::defaultPipelineConfigInfo(settings, swapChainExtent, extrusionPipelineLayout,
    //                                                     renderingInfo);

    //     settings.inputAssemblyInfo.topology = vk::PrimitiveTopology::eLineList;

    //     // bounding box vert buffer will be bound to the 1st index
    //     std::string boundVertPath = mediaPath + "shaders/boundingBox/bounding.vert";
    //     std::string boundFragPath = mediaPath + "shaders/boundingBox/bounding.frag";
    //     StarShader vert = StarShader(boundVertPath, Shader_Stage::vertex);
    //     StarShader frag = StarShader(boundFragPath, Shader_Stage::fragment);

    //     StarObject::boundBoxPipeline = std::make_unique<StarGraphicsPipeline>(vert, frag);
    //     boundBoxPipeline->init(device, extrusionPipelineLayout);
    // }
}

void star::StarObject::cleanupSharedResources(core::device::DeviceContext &device)
{
    // instanceDescriptorLayout.reset();
    // device.getDevice().getVulkanDevice().destroyPipelineLayout(extrusionPipelineLayout);
    // StarObject::triAdj_normalExtrusionPipeline.reset();
    // StarObject::tri_normalExtrusionPipeline.reset();

    // boundDescriptorLayout.reset();
    // device.getDevice().getVulkanDevice().destroyPipelineLayout(boundPipelineLayout);
    // StarObject::boundBoxPipeline.reset();
}

void star::StarObject::init(core::device::DeviceContext &context)
{
    auto submitter = std::make_shared<wrappers::graphics::policies::SubmitDescriptorRequestsPolicy>(
        getDescriptorRequests(context, 1));

    submitter->init(context.getEventBus());
}

void star::StarObject::cleanupRender(core::device::DeviceContext &context)
{
    // One-shot work is owned and cleaned by the pass request; this object only observes it.
    m_setup = nullptr;

    // normalExtrusionPipeline->cleanupRender(context.getDevice());
    // this->normalExtrusionPipeline.reset();

    // this->setLayout.reset();

    // cleanup any material (the manager owns the records; this only runs each material's GPU cleanup)
    auto &materialManager = context.getGraphicsManagers().materialManager;
    for (const Handle &handle : m_materialHandles)
    {
        if (auto *material = materialManager.getMaterial(handle))
            material->cleanupRender(context);
    }

    if (m_instanceShaderInfo)
    {
        m_instanceShaderInfo->cleanupRender(context.getDevice());
        m_instanceShaderInfo.reset();
    }
}

star::Handle star::StarObject::buildPipeline(core::device::DeviceContext &context, vk::Extent2D swapChainExtent,
                                             vk::PipelineLayout pipelineLayout,
                                             const core::renderer::RenderingTargetInfo &renderInfo)
{
    PipelineProvider provider = getPipelineProvider(pipelineLayout);

    command::pipeline::CreatePipeline cmd;

    if (provider.getType() == PipelineType::Compute)
    {
        cmd.setComputePipeline().setPipelineLayout(provider.getLayout());

        for (const auto &shader : provider.getShaders())
        {
            cmd.addShaderHandle(shader);
        }
    }
    else
    {
        cmd.setGraphicsPipeline()
            .setPipelineLayout(provider.getLayout())
            .setSwapChainExtent(swapChainExtent)
            .setRenderingTargetInfo(renderInfo)
            .setGraphicsOverrides(provider.getGraphicsOverrides());

        for (const auto &shader : provider.getShaders())
        {
            cmd.addShaderHandle(shader);
        }
    }

    context.getCmdBus().submit(cmd);
    return cmd.getReply().get();
}

star::PipelineProvider star::StarObject::getPipelineProvider(vk::PipelineLayout pipelineLayout)
{
    return PipelineProvider::Builder()
        .setShaders({m_vertexShaderHandle, m_fragmentShaderHandle})
        .setPipelineLayout(pipelineLayout)
        .build();
}

star::StarEntity &star::StarObject::getInstance(size_t index)
{
    return m_instanceInfo.getInstance(index);
}

const star::StarEntity &star::StarObject::getInstance(size_t index) const
{
    return m_instanceInfo.getInstance(index);
}

void star::StarObject::prepRender(star::core::device::DeviceContext &context, Handle commandBuffer)
{
    // Create materials once, now that the owning pass's command buffer is known. The service applies the
    // material's transfer waits and one-shot prep directly to that pass.
    if (m_materialHandles.empty() && !m_materialProviders.empty())
    {
        for (auto &provider : m_materialProviders)
        {
            auto made = provider->make(context);
            command::material::MakeMaterial cmd{std::move(made.material), std::move(made.waits), std::move(made.prep),
                                                commandBuffer, std::move(made.conditions)};
            context.getCmdBus().submit(cmd);
            m_materialHandles.push_back(cmd.getReply().get());
        }

        m_materialProviders.clear();
    }

    prepStarObject(context);
}

void star::StarObject::onDescriptorPoolReady(star::core::device::DeviceContext &context,
                                             StarShaderInfo::Builder fullEngineBuilder,
                                             vk::PipelineLayout pipelineLayout,
                                             const core::renderer::RenderingTargetInfo &renderingInfo,
                                             uint32_t globalSetCount, star::Handle commandBuffer)
{
    m_globalSetCount = globalSetCount;

    this->pipeline = buildPipeline(context, context.getEngineResolution(), pipelineLayout, renderingInfo);

    prepMaterials(context, fullEngineBuilder, commandBuffer);

    registerMeshTransferWaits(context, commandBuffer);
}

void star::StarObject::onDescriptorPoolReady(core::device::DeviceContext &context,
                                             star::StarShaderInfo::Builder fullEngineBuilder, Handle sharedPipeline,
                                             uint32_t globalSetCount, star::Handle commandBuffer)
{
    m_globalSetCount = globalSetCount;

    this->sharedPipeline = sharedPipeline;

    prepMaterials(context, fullEngineBuilder, commandBuffer);

    registerMeshTransferWaits(context, commandBuffer);
}

void star::StarObject::prepStarObject(core::device::DeviceContext &context)
{
    createInstanceBuffers(context);

    this->meshes = loadMeshes(context);
    m_deviceID = context.getDeviceID();

    const uint32_t graphicsFamilyIndex =
        core::helper::GetEngineDefaultQueue(context.getEventBus(), context.getGraphicsManagers().queueManager,
                                            star::Queue_Type::Tgraphics)
            ->getParentQueueFamilyIndex();

    {
        std::vector<Vertex> bbVerts;
        std::vector<uint32_t> bbInds;

        calculateBoundingBox(bbVerts, bbInds);

        this->boundingBoxVertBuffer = ManagerRenderResource::addRequest(
            m_deviceID, std::make_unique<TransferRequest::VertInfo<>>(graphicsFamilyIndex, std::move(bbVerts)));

        this->boundingBoxIndexBuffer = ManagerRenderResource::addRequest(
            m_deviceID, std::make_unique<TransferRequest::IndicesInfo>(graphicsFamilyIndex, std::move(bbInds)));
    }

    prepareMeshes(context);
}

star::core::renderer::RenderingContext star::StarObject::buildRenderingContext(
    star::core::device::DeviceContext &context)
{
    return core::renderer::RenderingContext{.pipeline = &context.getPipelineManager().get(pipeline)->builtPipeline};
}

star::StarObject::StarObject(std::vector<std::unique_ptr<IMaterialProvider>> materialProviders)
    : m_materialProviders(std::move(materialProviders))
{
}

void star::StarObject::recordPreRenderPassCommands(vk::CommandBuffer commandBuffer,
                                                   const common::FrameTracker &frameTracker, uint64_t frameIndex,
                                                   const core::graphics::RecordingSubmissionInfo *recordingInfo)
{
    (void)recordingInfo; // One-shot setup is now recorded by the owning pass, not this object.

    const uint8_t frameInFlightIndex = frameTracker.getCurrent().getFrameInFlightIndex();

    if (!isKnownToBeReadyForRecordRender(frameInFlightIndex))
        return;

    recordDependentDataPipelineBarriers(commandBuffer, frameTracker, frameIndex);
}

void star::StarObject::recordRenderPassCommands(vk::CommandBuffer commandBuffer, vk::PipelineLayout pipelineLayout,
                                                uint8_t swapChainIndexNum, uint64_t frameIndex)
{
    if (m_setup && !m_setup->isDone())
        return;

    if (!isKnownToBeReadyForRecordRender(swapChainIndexNum))
        return;

    assert(renderingContext.pipeline != nullptr && "Pipeline needs to be included in creating the rendering context");

    renderingContext.pipeline->bind(commandBuffer);

    // Bind the per-object instance-UBO set once for all of this object's meshes.
    // The render phase binds the global set (camera/lights) once per frame before
    // iterating render groups; each mesh only rebinds its own material set.
    if (m_instanceShaderInfo)
    {
        assert(m_instanceShaderInfo->getNumDescriptorSets(swapChainIndexNum) <= m_instanceDescriptors.size());
        size_t numWritten = 0;
        m_instanceShaderInfo->getDescriptors(swapChainIndexNum, m_instanceDescriptors.data(), numWritten);
        if (numWritten != 0)
        {
            commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, pipelineLayout, m_globalSetCount,
                                             numWritten, m_instanceDescriptors.data(), 0, nullptr);
        }
    }

    for (auto &rmesh : this->meshes)
    {
        uint32_t instanceCount;
        star::common::casts::SafeCast<size_t, uint32_t>(m_instanceInfo.getSize(), instanceCount);
        rmesh.recordRenderPassCommands(commandBuffer, pipelineLayout, swapChainIndexNum, instanceCount,
                                       m_materialSetStartIndex);
    }

    if (this->drawNormals)
        recordDrawCommandNormals(commandBuffer);
    if (this->drawBoundingBox)
        recordDrawCommandBoundingBox(commandBuffer, swapChainIndexNum);
}

star::StarEntity &star::StarObject::createInstance()
{
    return m_instanceInfo.create();
}

void star::StarObject::frameUpdate(core::device::DeviceContext &context, uint8_t frameInFlightIndex,
                                   Handle targetCommandBuffer,
                                   const star::core::graphics::SemaphoreSyncPoint &transferReuqestSyncInfo)
{
    // Observe the owning pass's setup for the draw gate. The work itself is handed over by the app's TriggerPass.
    if (targetCommandBuffer.isInitialized())
        m_setup = &context.getManagerCommandBuffer().m_manager.get(targetCommandBuffer).renderResourceSetup;

    if (!isReady && isRenderReady(context))
        isReady = true;

    if (isReady)
    {
        renderingContext = buildRenderingContext(context);

        updateDependentData(context, frameInFlightIndex, targetCommandBuffer, transferReuqestSyncInfo);
    }
}

std::vector<std::shared_ptr<star::StarDescriptorSetLayout>> star::StarObject::getDescriptorSetLayouts(
    core::device::DeviceContext &context)
{
    auto allSets = std::vector<std::shared_ptr<star::StarDescriptorSetLayout>>();
    auto staticSetBuilder = StarDescriptorSetLayout::Builder();

    StarDescriptorSetLayout::Builder updateSetBuilder =
        StarDescriptorSetLayout::Builder()
            .addBinding(0, vk::DescriptorType::eUniformBuffer, vk::ShaderStageFlagBits::eVertex)
            .addBinding(1, vk::DescriptorType::eUniformBuffer, vk::ShaderStageFlagBits::eVertex);
    allSets.emplace_back(updateSetBuilder.build());

    if (!m_materialProviders.empty())
    {
        m_materialProviders.front()->addDescriptorSetLayoutsTo(staticSetBuilder);
    }
    else
    {
        assert(!m_materialHandles.empty() && "Materials should always exist");
        context.getGraphicsManagers()
            .materialManager.getMaterial(m_materialHandles.front())
            ->addDescriptorSetLayoutsTo(staticSetBuilder);
    }
    auto staticSet = staticSetBuilder.build();

    if (staticSet->getBindings().size() > 0)
        allSets.push_back(std::move(staticSet));

    return allSets;
}

void star::StarObject::prepareMeshes(star::core::device::DeviceContext &device)
{
    assert(this->meshes.size() > 0 && "Meshes need to be provided");

    for (auto &mesh : this->meshes)
    {
        mesh.prepRender(device);
    }
}

void star::StarObject::prepMaterials(star::core::device::DeviceContext &context,
                                     star::StarShaderInfo::Builder &frameBuilder, star::Handle commandBuffer)
{
    assert(!m_materialHandles.empty() && "Mesh materials should exist");

    const uint8_t numFramesInFlight = context.frameTracker().getSetup().getNumFramesInFlight();

    // Build the per-object instance-UBO set once. Previously this set was pushed
    // into the shared builder and duplicated into every material's StarShaderInfo;
    // it is identical across all meshes and only needs to be allocated, written,
    // and bound once per object. It occupies set index m_globalSetCount (right
    // after the render-phase global set).
    {
        std::shared_ptr<StarDescriptorSetLayout> instanceLayout =
            StarDescriptorSetLayout::Builder()
                .addBinding(0, vk::DescriptorType::eUniformBuffer, vk::ShaderStageFlagBits::eVertex)
                .addBinding(1, vk::DescriptorType::eUniformBuffer, vk::ShaderStageFlagBits::eVertex)
                .build();
        instanceLayout->prepRender(context.getDevice());

        auto instanceBuilder =
            StarShaderInfo::Builder(frameBuilder.getDeviceID(), frameBuilder.getDevice(), frameBuilder.getPool(),
                                    numFramesInFlight, frameBuilder.getBufferManager(), frameBuilder.getImageManager())
                .addSetLayout(instanceLayout);
        for (uint8_t i = 0; i < numFramesInFlight; i++)
        {
            const auto &instanceModelHandle = m_instanceInfo.getControllerModel().getHandle(i);
            const auto &instanceNormalHandle = m_instanceInfo.getControllerNormal().getHandle(i);

            instanceBuilder.startOnFrameIndex(i);
            instanceBuilder.startSet();
            instanceBuilder.add(StarShaderInfo::BufferInfo{instanceModelHandle});
            instanceBuilder.add(StarShaderInfo::BufferInfo{instanceNormalHandle});
        }
        m_instanceShaderInfo = instanceBuilder.build();
    }

    // Build the per-mesh (material) set layout once. All materials in an object
    // share a compatible layout because objects in a render group share a shader.
    auto &materialManager = context.getGraphicsManagers().materialManager;
    auto staticSetBuilder = StarDescriptorSetLayout::Builder();
    materialManager.getMaterial(m_materialHandles.front())->addDescriptorSetLayoutsTo(staticSetBuilder);
    std::shared_ptr<StarDescriptorSetLayout> materialSetLayout = staticSetBuilder.build();
    const bool hasMaterialSet = materialSetLayout->getBindings().size() > 0;
    if (hasMaterialSet)
        materialSetLayout->prepRender(context.getDevice());

    // The material set follows the global set and the instance set.
    m_materialSetStartIndex = m_globalSetCount + 1;

    // Give each material its own builder containing only the material set layout
    // (if any), so the material's StarShaderInfo owns only its per-mesh set(s)
    // instead of a copy of the global + instance sets.
    for (const Handle &handle : m_materialHandles)
    {
        auto materialBuilder =
            StarShaderInfo::Builder(frameBuilder.getDeviceID(), frameBuilder.getDevice(), frameBuilder.getPool(),
                                    numFramesInFlight, frameBuilder.getBufferManager(), frameBuilder.getImageManager());
        if (hasMaterialSet)
            materialBuilder.addSetLayout(materialSetLayout);

        if (auto *material = materialManager.getMaterial(handle))
            material->prepRender(context, numFramesInFlight, materialBuilder, commandBuffer);
    }
}

void star::StarObject::registerMeshTransferWaits(star::core::device::DeviceContext &context, star::Handle commandBuffer)
{
    for (auto &mesh : this->meshes)
        mesh.registerTransferWaits(context, commandBuffer);
}

void star::StarObject::createInstanceBuffers(star::core::device::DeviceContext &context)
{
    assert(m_instanceInfo.getSize() > 0 &&
           "Call to create instance buffers made but this object does not have any instances");
    assert(m_instanceInfo.getSize() < 1024 && "Max number of supported instances is 1024");

    m_instanceInfo.prepRender(context, context.frameTracker().getSetup().getNumFramesInFlight());
}

void star::StarObject::createBoundingBox(std::vector<Vertex> &verts, std::vector<uint32_t> &inds)
{
    std::array<glm::vec3, 2> bbBounds = this->meshes.front().getBoundingBoxCoords();

    for (size_t i = 1; i < this->meshes.size(); i++)
    {
        std::array<glm::vec3, 2> curbbBounds = this->meshes.at(i).getBoundingBoxCoords();

        if (curbbBounds[0].x < bbBounds[0].x)
            bbBounds[0].x = curbbBounds[0].x;
        if (curbbBounds[0].y < bbBounds[0].y)
            bbBounds[0].y = curbbBounds[0].y;
        if (curbbBounds[0].z < curbbBounds[0].z)
            bbBounds[0].z = curbbBounds[0].z;

        if (curbbBounds[1].x > bbBounds[1].x)
            bbBounds[1].x = curbbBounds[1].x;
        if (curbbBounds[1].y > bbBounds[1].y)
            bbBounds[1].y = curbbBounds[1].y;
        if (curbbBounds[1].z > bbBounds[1].z)
            bbBounds[1].z = curbbBounds[1].z;
    }

    star::GeometryHelpers::calculateAxisAlignedBoundingBox(bbBounds[0], bbBounds[1], verts, inds, true);
}

void star::StarObject::recordDrawCommandNormals(vk::CommandBuffer commandBuffer)
{
    // uint32_t ib = 0;

    // // assuming all meshes have same packing approach at this point. Should have checked earlier on during load time
    // bool useAdjPipe = this->getMeshes().front()->hasAdjacentVertsPacked();

    // if (useAdjPipe)
    //     StarObject::triAdj_normalExtrusionPipeline->bind(commandBuffer);
    // else
    //     StarObject::tri_normalExtrusionPipeline->bind(commandBuffer);

    // commandBuffer.setLineWidth(1.0f);

    // for (auto &rmesh : this->getMeshes())
    // {
    //     uint32_t instanceCount = static_cast<uint32_t>(this->instances.size());
    //     uint32_t indexCount = rmesh->getNumIndices();
    //     commandBuffer.drawIndexed(indexCount, instanceCount, ib, 0, 0);

    //     ib += rmesh->getNumIndices();
    // }
}

void star::StarObject::recordDrawCommandBoundingBox(vk::CommandBuffer commandBuffer, int inFlightIndex)
{
    // vk::DeviceSize offsets{};
    // commandBuffer.bindVertexBuffers(
    //     0, ManagerRenderResource::getBuffer(m_deviceID, this->boundingBoxVertBuffer).getVulkanBuffer(), offsets);
    // commandBuffer.bindIndexBuffer(
    //     ManagerRenderResource::getBuffer(m_deviceID, this->boundingBoxIndexBuffer).getVulkanBuffer(), 0,
    //     vk::IndexType::eUint32);

    // this->boundBoxPipeline->bind(commandBuffer);
    // commandBuffer.setLineWidth(1.0f);

    // commandBuffer.drawIndexed(this->boundingBoxIndsCount, 1, 0, 0, 0);
}

void star::StarObject::calculateBoundingBox(std::vector<Vertex> &verts, std::vector<uint32_t> &inds)
{
    assert(this->meshes.size() > 0 && "This function must be called after meshes are loaded");

    this->createBoundingBox(verts, inds);
    this->boundingBoxIndsCount = inds.size();
}

std::vector<std::pair<vk::DescriptorType, const uint32_t>> star::StarObject::getDescriptorRequests(
    core::device::DeviceContext &context, uint8_t numFramesInFlight)
{
    std::vector<std::pair<vk::DescriptorType, const uint32_t>> requests{
        std::make_pair(vk::DescriptorType::eUniformBuffer, 2), std::make_pair(vk::DescriptorType::eStorageBuffer, 2)};

    if (!m_materialProviders.empty())
    {
        for (const auto &provider : m_materialProviders)
        {
            auto matRequests = provider->getDescriptorRequests(numFramesInFlight);
            for (auto &type : matRequests)
            {
                requests.push_back(std::move(type));
            }
        }

        return requests;
    }

    auto &materialManager = context.getGraphicsManagers().materialManager;
    for (const Handle &handle : m_materialHandles)
    {
        auto *material = materialManager.getMaterial(handle);
        if (material == nullptr)
            continue;

        auto matRequests = material->getDescriptorRequests(numFramesInFlight);
        for (auto &type : matRequests)
        {
            requests.push_back(std::move(type));
        }
    }

    return requests;
}

bool star::StarObject::isRenderReady(core::device::DeviceContext &context)
{
    assert(this->meshes.size() > 0 &&
           "Meshes have not yet been prepared. Need to have been created in the constructors");

    if (!context.getPipelineManager().get(this->pipeline)->isReady())
    {
        return false;
    }
    // The per-object instance set is no longer checked through each mesh's
    // material (which now only owns its per-mesh set), so check it here.
    if (m_instanceShaderInfo &&
        !m_instanceShaderInfo->isReady(context.frameTracker().getCurrent().getFrameInFlightIndex()))
    {
        return false;
    }
    for (size_t i{0}; i < meshes.size(); i++)
    {
        if (!meshes[i].isKnownToBeReady(context.frameTracker().getCurrent().getFrameInFlightIndex()))
        {
            return false;
        }
    }

    return true;
}

void star::StarObject::updateDependentData(core::device::DeviceContext &context, uint8_t frameInFlightIndex,
                                           Handle targetCommandBuffer,
                                           const star::core::graphics::SemaphoreSyncPoint &transferReuqestSyncInfo)
{
    updateInstanceData(context, frameInFlightIndex, targetCommandBuffer, transferReuqestSyncInfo);
}

void star::StarObject::updateInstanceData(core::device::DeviceContext &context, uint8_t frameInFlightIndex,
                                          Handle targetCommandBuffer,
                                          const star::core::graphics::SemaphoreSyncPoint &transferReuqestSyncInfo)
{
    bool updateInstanceModel = false, updateInstanceNormal = false;

    {
        const auto [submitted, semaphoreRecord] = m_instanceInfo.getControllerModel().submitUpdateIfNeeded(
            context, frameInFlightIndex, transferReuqestSyncInfo);
        if (submitted)
        {
            updateInstanceModel = true;

            star::core::transfer::RegisterTransferWait(
                context, targetCommandBuffer, m_instanceInfo.getControllerModel().getHandle(frameInFlightIndex),
                semaphoreRecord, vk::PipelineStageFlagBits::eVertexShader | vk::PipelineStageFlagBits::eFragmentShader);
        }
    }

    {
        const auto [submitted, semaphoreRecord] = m_instanceInfo.getControllerNormal().submitUpdateIfNeeded(
            context, frameInFlightIndex, transferReuqestSyncInfo);
        if (submitted)
        {
            updateInstanceNormal = true;

            star::core::transfer::RegisterTransferWait(
                context, targetCommandBuffer, m_instanceInfo.getControllerNormal().getHandle(frameInFlightIndex),
                semaphoreRecord, vk::PipelineStageFlagBits::eVertexShader | vk::PipelineStageFlagBits::eFragmentShader);
        }
    }

    if (updateInstanceNormal)
    {
        renderingContext.addBufferToRenderingContext(
            context, m_instanceInfo.getControllerNormal().getHandle(frameInFlightIndex));
    }

    if (updateInstanceModel)
    {
        renderingContext.addBufferToRenderingContext(context,
                                                     m_instanceInfo.getControllerModel().getHandle(frameInFlightIndex));
    }
}

bool star::StarObject::isKnownToBeReadyForRecordRender(uint8_t frameInFlightIndex)
{
    if (!isReady)
    {
        return false;
    }

    for (auto &rmesh : this->meshes)
    {
        if (!rmesh.isKnownToBeReady(frameInFlightIndex))
        {
            return false;
        }
    }

    return true;
}

void star::StarObject::recordDependentDataPipelineBarriers(vk::CommandBuffer commandBuffer,
                                                           const common::FrameTracker &frameTracker,
                                                           uint64_t frameIndex)
{
    const uint8_t frameInFlightIndex = frameTracker.getCurrent().getFrameInFlightIndex();

    auto barriers = std::vector<vk::BufferMemoryBarrier2>();

    if (m_instanceInfo.getControllerModel().willBeUpdatedThisFrame(frameIndex, frameTracker))
    {
        barriers.emplace_back(
            vk::BufferMemoryBarrier2()
                .setSrcStageMask(vk::PipelineStageFlagBits2::eTransfer)
                .setSrcAccessMask(vk::AccessFlagBits2::eTransferWrite)
                .setDstStageMask(vk::PipelineStageFlagBits2::eVertexShader |
                                 vk::PipelineStageFlagBits2::eFragmentShader)
                .setDstAccessMask(vk::AccessFlagBits2::eUniformRead | vk::AccessFlagBits2::eShaderRead)
                .setSrcQueueFamilyIndex(vk::QueueFamilyIgnored)
                .setDstQueueFamilyIndex(vk::QueueFamilyIgnored)
                .setBuffer(renderingContext.bufferTransferRecords.get(
                    m_instanceInfo.getControllerModel().getHandle(frameInFlightIndex)))
                .setSize(vk::WholeSize));
    }

    if (m_instanceInfo.getControllerNormal().willBeUpdatedThisFrame(frameIndex, frameTracker))
    {
        barriers.emplace_back(
            vk::BufferMemoryBarrier2()
                .setSrcStageMask(vk::PipelineStageFlagBits2::eTransfer)
                .setSrcAccessMask(vk::AccessFlagBits2::eTransferWrite)
                .setDstStageMask(vk::PipelineStageFlagBits2::eVertexShader |
                                 vk::PipelineStageFlagBits2::eFragmentShader)
                .setDstAccessMask(vk::AccessFlagBits2::eUniformRead | vk::AccessFlagBits2::eShaderRead)
                .setSrcQueueFamilyIndex(vk::QueueFamilyIgnored)
                .setDstQueueFamilyIndex(vk::QueueFamilyIgnored)
                .setBuffer(renderingContext.bufferTransferRecords.get(
                    m_instanceInfo.getControllerNormal().getHandle(frameInFlightIndex)))
                .setSize(vk::WholeSize));
    }

    if (barriers.size() > 0)
    {
        commandBuffer.pipelineBarrier2(vk::DependencyInfo()
                                           .setBufferMemoryBarrierCount(barriers.size())
                                           .setPBufferMemoryBarriers(barriers.data()));
    }
}
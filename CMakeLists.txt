cmake_minimum_required (VERSION 3.20)

SET(STARLIGHT_NAME "starlight")
project(${STARLIGHT_NAME}
    LANGUAGES C CXX
    VERSION 1.8.3
)

# UndefinedBehaviorSanitizer (mirrors the superproject's STAR_ENABLE_UBSAN).
option(STAR_ENABLE_UBSAN "Enable UBSan" OFF)
if(STAR_ENABLE_UBSAN)
	if(NOT _star_ubsan_applied
			AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU"
			AND NOT CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
		message("${PROJECT_NAME} - Enable UBSAN")
		add_compile_options(-fsanitize=undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
		add_link_options(-fsanitize=undefined)
		set(_star_ubsan_applied TRUE)
	elseif(NOT _star_ubsan_applied)
		message(STATUS "${PROJECT_NAME} - UBSan unavailable for ${CMAKE_CXX_COMPILER_ID} on this toolchain; skipping")
	endif()
endif()

include(CheckIncludeFile)
set(CMAKE_FIND_PACKAGE_PREFER_CONFIG TRUE)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(STARLIGHT_BUILD_TESTS "Build starlight unit tests" OFF)

if (APPLE)
    set(CMAKE_MACOSX_RPATH 1)
elseif(WIN32)
    set(CMAKE_FIND_LIBRARY_PREFIXES "")
else() 
    set(ENABLE_RTTI ON CACHE BOOL "" FORCE)
endif()

find_package(starlight_common REQUIRED) 

# Vendored projects enable -Werror by default. Keep those flags out of
# third-party builds; STAR_ENABLE_WARNINGS is scoped to first-party targets.
set(SHADERC_ENABLE_WERROR_COMPILE OFF CACHE BOOL "" FORCE)
set(SPIRV_WERROR OFF CACHE BOOL "" FORCE)
set(BUILD_WERROR OFF CACHE BOOL "" FORCE)

set(VULKAN_VERSION "1.4.313.0")
find_package(Vulkan ${VULKAN_VERSION} REQUIRED)

set(SPIRV_HEADERS_SKIP_EXAMPLES ON CACHE BOOL "" FORCE)
add_subdirectory("extern/spirv_headers")

set(SPIRV_SKIP_EXECUTABLES ON CACHE BOOL "" FORCE)
set(SPIRV_SKIP_TESTS ON CACHE BOOL "" FORCE)
add_subdirectory("extern/spirv_tools")

set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_JS OFF CACHE BOOL "" FORCE)
add_subdirectory("extern/glslang")

find_package(glm CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(nlohmann_json 3.12.0 REQUIRED)
find_package(tinyobjloader CONFIG REQUIRED)
find_package(Boost REQUIRED COMPONENTS container thread filesystem log log_setup)
find_package(Ktx CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_package(absl CONFIG REQUIRED)
find_package(TIFF REQUIRED)
find_package(tinyexr CONFIG REQUIRED)

# add all necessary dependencies
set(SPIRV_REFLECT_EXECUTABLE OFF CACHE BOOL "" FORCE)
set(SPIRV_REFLECT_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("extern/spirv_reflect")

set(SHADERC_SKIP_EXAMPLES ON CACHE BOOL "" FORCE)
set(SHADERC_SKIP_TESTS ON CACHE BOOL "" FORCE)
set(SHADERC_ENABLE_SHARED_CRT ON CACHE BOOL "" FORCE)
set(SHADERC_SKIP_COPYRIGHT_CHECK ON CACHE BOOL "" FORCE)
add_subdirectory("extern/shaderc")

set(${STARLIGHT_NAME}_SOURCE
    "src/starlight/StarEngine.cpp"
    "src/starlight/core/CommandSubmitter.cpp"
    "src/starlight/core/ShaderMacroDefinitions.cpp"
    "src/starlight/core/helper/queue/QueueHelpers.cpp"
    "src/starlight/core/helper/command_buffer/CommandBufferHelpers.cpp"
    "src/starlight/core/helper/device/DeviceHelpers.cpp"
    "src/starlight/core/helper/material/MaterialHelpers.cpp"
    "src/starlight/core/helper/readiness_condition/ReadinessConditionHelpers.cpp"
    "src/starlight/core/helper/render_phase/RenderPhaseHelpers.cpp"
    "src/starlight/core/helper/resource/ResourceHelpers.cpp"
    "src/starlight/core/helper/star_mesh/StarMeshHelpers.cpp"
    "src/starlight/core/helper/star_object/StarObjectHelpers.cpp"
    "src/starlight/data_structure/dynamic/ThreadSharedObjectPool.cpp"
    "src/starlight/core/WorkerPool.cpp"
    "src/starlight/core/CommandBus.cpp"
    "src/starlight/command/CreateObject.cpp"
    "src/starlight/command/command_order/DeclarePass.cpp"
    "src/starlight/command/command_order/TriggerPass.cpp"
    "src/starlight/command/command_order/DeclareDependency.cpp"
    "src/starlight/command/command_order/GetPassInfo.cpp"
    "src/starlight/service/detail/material/SwapRetirements.cpp"
    "src/starlight/service/detail/scene_loader/ObjectReader.cpp"
    "src/starlight/command/detail/create_object/FromObjFileLoader.cpp"
    "src/starlight/command/SaveSceneState.cpp"
    "src/starlight/command/FileIO/WriteToFile.cpp"
    "src/starlight/command/FileIO/ReadFromFile.cpp"
    "src/starlight/util/io/SearchPolicy.cpp"
    "src/starlight/util/io/ReadPng.cpp"
    "src/starlight/util/io/ReadExr.cpp"
    "src/starlight/structs/PngData.cpp"
    "src/starlight/structs/ExrData.cpp"
    "src/starlight/command/task_scheduler/SubmitTask.cpp"
    "src/starlight/command/GetScreenCaptureSyncInfo.cpp"
    "src/starlight/command/headless_render_result_write/GetFileNameForFrame.cpp"
    "src/starlight/command/headless_render_result_write/GetSetOutputDir.cpp"
    "src/starlight/core/logging/LoggingFactory.cpp"
    "src/starlight/core/ExceptionsFactory.cpp"
    "src/starlight/core/logging/LoggerFileBackend.cpp"
    "src/starlight/core/renderer/FrameData.cpp"
    "src/starlight/core/renderer/DescriptorRecipe.cpp"
    "src/starlight/core/renderer/RenderTargets.cpp"
    "src/starlight/core/renderer/RendererBase.cpp"
    "src/starlight/core/renderer/RenderPhase.cpp"
    "src/starlight/core/renderer/DefaultRenderPhase.cpp"
    "src/starlight/core/renderer/DefaultRenderPhaseProvider.cpp"
    "src/starlight/core/renderer/HeadlessRenderPhase.cpp"
    "src/starlight/core/renderer/HeadlessRenderPhaseProvider.cpp"
    "src/starlight/core/renderer/RenderingTargetInfo.cpp"
    "src/starlight/core/renderer/RenderingContext.cpp"
    "src/starlight/core/renderer/CaptureCapableRenderer.cpp"
    "src/starlight/core/renderer/EdgeSubmission.cpp"
    "src/starlight/core/renderer/RenderPhaseHelpers.cpp"
    "src/starlight/core/condition/RegisterTransferWait.cpp"
    "src/starlight/core/condition/ReadinessCondition.cpp"
    "src/starlight/core/condition/ConditionHandler.cpp"
    "src/starlight/object/StarObject.cpp"
    "src/starlight/virtual/ModulePlug/ManagerPlug.cpp"
    "src/starlight/virtual/StarMesh.cpp"
    "src/starlight/virtual/StarScene.cpp"
    "src/starlight/virtual/StarShader.cpp" 
    "src/starlight/virtual/StarMaterial.cpp" 
    "src/starlight/virtual/StarCamera.cpp"
    "src/starlight/virtual/StarPipeline.cpp"
    "src/starlight/virtual/StarEntity.cpp"
    "src/starlight/virtual/TransferRequest_Texture.cpp"
    "src/starlight/virtual/TransferRequest_Memory.cpp"
    "src/starlight/virtual/TransferRequest_Buffer.cpp"
    "src/starlight/virtual/ManagerController_Controller.cpp"
    "src/starlight/virtual/ManagerController_RenderResource_Buffer.cpp"
    "src/starlight/virtual/ManagerController_RenderResource_Texture.cpp"
    "src/starlight/wrappers/graphics/StarDescriptorBuilders.cpp"  
    "src/starlight/wrappers/graphics/StarGraphicsPipeline.cpp"  
    "src/starlight/wrappers/graphics/StarComputePipeline.cpp"
    "src/starlight/wrappers/graphics/StarRenderPass.cpp"
    "src/starlight/wrappers/graphics/StarCommandBuffer.cpp"
    "src/starlight/wrappers/graphics/StarShaderInfo.cpp"
    "src/starlight/wrappers/graphics/StarQueueFamily.cpp"
    "src/starlight/wrappers/graphics/StarQueue.cpp"
    "src/starlight/wrappers/graphics/StarCommandPool.cpp"
    "src/starlight/wrappers/Allocator.cpp"
    "src/starlight/wrappers/graphics/StarTextures/FormatInfo.cpp"
    "src/starlight/wrappers/graphics/StarTextures/Texture.cpp"
    "src/starlight/wrappers/graphics/StarTextures/TextureView.cpp"
    "src/starlight/wrappers/graphics/StarPipelineConstants.cpp"
    "src/starlight/wrappers/graphics/StarTextures/Resources.cpp"
    "src/starlight/wrappers/graphics/StarTextures/AllocatedResources.cpp"
    "src/starlight/wrappers/graphics/policies/GenericBufferCreateAllocatePolicy.cpp"
    "src/starlight/wrappers/graphics/policies/SubmitDescriptorRequestsPolicy.cpp"
    "src/starlight/wrappers/graphics/StarBuffers/Buffer.cpp"
    "src/starlight/wrappers/graphics/StarBuffers/Resources.cpp"
    "src/starlight/wrappers/graphics/QueueFamilyIndices.cpp"
    "src/starlight/factory/TextureFactory.cpp"
    "src/starlight/factory/BufferFactory.cpp"
    "src/starlight/core/waiter/one_shot/CreateDescriptorsOnEventPolicy.cpp"
    "src/starlight/managers/ManagerRenderResource.cpp"
    "src/starlight/core/HandleContainer.cpp"
    "src/starlight/core/LinearHandleContainer.cpp"
    "src/starlight/core/MappedHandleContainer.cpp"
    "src/starlight/core/ManagedHandleContainer.cpp"
    "src/starlight/core/device/managers/ManagerBase.cpp"
    "src/starlight/core/device/managers/ManagerCommandBuffer.cpp"
    "src/starlight/core/device/managers/Shader.cpp"
    "src/starlight/core/device/managers/Pipeline.cpp"
    "src/starlight/core/device/managers/Manager.cpp"
    "src/starlight/core/device/managers/ManagerEventBusTies.cpp"
    "src/starlight/core/device/managers/TaskCreatedResourceManager.cpp"
    "src/starlight/core/device/managers/GraphicsContainer.cpp"
    "src/starlight/core/device/managers/Semaphore.cpp"
    "src/starlight/core/device/managers/Fence.cpp"
    "src/starlight/core/device/managers/DescriptorPool.cpp"
    "src/starlight/core/device/managers/Image.cpp"
    "src/starlight/core/device/managers/Material.cpp"
    "src/starlight/core/device/managers/Buffer.cpp"
    "src/starlight/core/device/managers/Queue.cpp"
    "src/starlight/core/device/system/event/ShaderCompiled.cpp"
    "src/starlight/core/device/system/event/ManagerRequest.cpp"
    "src/starlight/event/ConsumeDescriptorRequests.cpp"
    "src/starlight/event/EnginePhaseComplete.cpp"
    "src/starlight/event/TriggerScreenshot.cpp"
    "src/starlight/event/RenderReadyForFinalization.cpp"
    "src/starlight/event/PrepForNextFrame.cpp"
    "src/starlight/event/FrameComplete.cpp"
    "src/starlight/event/RegisterMainGraphicsRenderer.cpp"
    "src/starlight/event/StartOfNextFrame.cpp"
    "src/starlight/event/ManagerReservedMemoryUpdate.cpp"
    "src/starlight/event/MaterialSwapRolledBack.cpp"
    "src/starlight/event/MaterialSwapCommitted.cpp"
    "src/starlight/event/GetQueue.cpp"
    "src/starlight/event/DescriptorPoolReady.cpp"
    "src/starlight/policy/command/ListenFor.cpp"
    "src/starlight/policy/command/ListenForCreateObject.cpp"
    "src/starlight/policy/command/ListenForSaveSceneState.cpp"
    "src/starlight/policy/command/ListenForGetScreenCaptureSyncInfo.cpp"
    "src/starlight/policy/ListenForPrepForNextFramePolicy.cpp"
    "src/starlight/policy/ListenForFrameCompletePolicy.cpp"
    "src/starlight/policy/ListenForEnginePhaseCompletePolicy.cpp"
    "src/starlight/policy/ListenForRegisterMainGraphicsRendererPolicy.cpp"
    "src/starlight/policy/ListenForRenderReadyForFinalization.cpp"
    "src/starlight/policy/ListenForStartOfNextFramePolicy.cpp"
    "src/starlight/core/service/Service.cpp"
    "src/starlight/service/SceneLoaderService.cpp"
    "src/starlight/service/MaterialService.cpp"
    "src/starlight/service/detail/scene_loader/SceneObjectTracker.cpp"
    "src/starlight/service/FrameInFlightControllerService.cpp"
    "src/starlight/service/ScreenCapture.cpp"
    "src/starlight/service/detail/screen_capture/WorkerControllerPolicies.cpp"
    "src/starlight/service/detail/screen_capture/CreateDependenciesPolicies.cpp"
    "src/starlight/service/detail/screen_capture/CopyDirectorPolicy.cpp"
    "src/starlight/service/detail/screen_capture/CalleeRenderDependencies.cpp"
    "src/starlight/service/detail/screen_capture/DeviceInfo.cpp"
    "src/starlight/service/detail/screen_capture/GPUSynchronizationInfo.cpp"
    "src/starlight/service/detail/screen_capture/CopyPlan.cpp"
    "src/starlight/service/detail/screen_capture/PerExtentResources.cpp"
    "src/starlight/service/detail/screen_capture/CopyResourceContainer.cpp"
    "src/starlight/service/detail/screen_capture/CopyCmdPolicy.cpp"
    "src/starlight/service/detail/screen_capture/ExecuteCmdBuffer.cpp"
    "src/starlight/service/QueueManagerService.cpp"
    "src/starlight/service/detail/queue_ownership/QueueOwnershipTracker.cpp"
    "src/starlight/service/HeadlessRenderResultWriteService.cpp"
    "src/starlight/service/IOService.cpp"
    "src/starlight/service/CommandOrderService.cpp"
    "src/starlight/service/EngineServices.cpp"
    "src/starlight/service/EngineServicesFactory.cpp"
    "src/starlight/service/TaskSchedulerService.cpp"
    "src/starlight/service/ShaderService.cpp"
    "src/starlight/service/TransferService.cpp"
    "src/starlight/ShaderResolver.cpp"
    "src/starlight/service/detail/command_order/EdgeDescription.cpp"
    "src/starlight/service/detail/command_order/TriggerDescription.cpp"
    "src/starlight/core/waiter/sync_renderer/Factory.cpp"
    "src/starlight/core/waiter/sync_renderer/SyncTargetRendererTimeline.cpp"
    "src/starlight/core/waiter/sync_renderer/SyncTargetRendererBinary.cpp"
    "src/starlight/core/waiter/sync_renderer/SyncTargetRenderer.cpp"
    "src/starlight/core/waiter/one_shot/GenericEvent.cpp"
    "src/starlight/core/service/InitParameters.cpp"
    "src/starlight/templates/StarApplication.cpp"
    "src/starlight/systems/StarRenderGroup.cpp" 
    "src/starlight/common/Compiler.cpp"
    "src/starlight/common/ThreadSharedResource.cpp"
    "src/starlight/common/materials/BumpMaterial.cpp"
    "src/starlight/common/materials/VertColorMaterial.cpp"
    "src/starlight/common/materials/HeightDisplacementMaterial.cpp"
    "src/starlight/object/BasicObject.cpp"
    "src/starlight/common/objects/Grid.cpp"
    "src/starlight/common/ConfigFile.cpp"
    "src/starlight/common/ConfigReader.cpp"
    "src/starlight/common/buffers/TransferRequest_GlobalInfo.cpp"
    "src/starlight/common/buffers/TransferRequest_InstanceModelInfo.cpp"
    "src/starlight/common/buffers/TransferRequest_InstanceNormalInfo.cpp"
    "src/starlight/common/buffers/TransferRequest_LightInfo.cpp"
    "src/starlight/common/buffers/TransferRequest_LightList.cpp"
    "src/starlight/common/buffers/TransferRequest_IndiciesInfo.cpp"
    "src/starlight/common/buffers/TransferRequest_VertInfo.cpp"
    "src/starlight/common/textures/TransferRequest_TextureFile.cpp"
    "src/starlight/common/textures/TransferRequest_CompressedTextureFile.cpp"
    "src/starlight/common/textures/TransferRequest_TextureData.cpp"
    "src/starlight/common/textures/SharedCompressedTexture.cpp"
    "src/starlight/common/controllers/ManagerController_RenderResource_GlobalInfo.cpp"
    "src/starlight/common/controllers/ManagerController_RenderResource_InstanceModelInfo.cpp"
    "src/starlight/common/controllers/ManagerController_RenderResource_InstanceNormalInfo.cpp"
    "src/starlight/common/controllers/ManagerController_RenderResource_LightInfo.cpp"
    "src/starlight/common/controllers/ManagerController_RenderResource_LightList.cpp"
    "src/starlight/common/materials/TextureMaterial.cpp"
    "src/starlight/common/helpers/GeometryHelpers.cpp"
    "src/starlight/common/helpers/FileHelpers.cpp"
    "src/starlight/core/actions/SwapMaterialAction.cpp"
    "src/starlight/internals/CommandBufferContainer.cpp"
    "src/starlight/internals/PreRecordActions.cpp"
    "src/starlight/internals/RecordingReadinessGate.cpp"
    "src/starlight/internals/OneTimeCommandBufferSynchronizer.cpp"
    "src/starlight/job/worker/Worker.cpp"
    "src/starlight/job/worker/DefaultWorker.cpp"
    "src/starlight/job/worker/detail/default_worker/BusyWaitTaskHandlingPolicy.cpp"
    "src/starlight/job/worker/detail/default_worker/SleepWaitTaskHandlingPolicy.cpp"
    "src/starlight/job/TransferWorker.cpp"
    "src/starlight/job/TaskContainer.cpp"
    "src/starlight/job/complete_tasks/CompleteTask.cpp"
    "src/starlight/job/complete_tasks/BuildPipeline.cpp"
    "src/starlight/job/complete_tasks/CompileShader.cpp"
    "src/starlight/job/tasks/Task.cpp"
    "src/starlight/job/tasks/TaskFactory.cpp"
    "src/starlight/job/tasks/WriteImageToDisk.cpp"
    "src/starlight/job/tasks/actions/WriteImageActions.cpp"
     "src/starlight/job/tasks/actions/WritePngImageAction.cpp"
     "src/starlight/job/tasks/actions/WritePngMaskAction.cpp"
     "src/starlight/job/tasks/actions/WriteTiffImageAction.cpp"
    "src/starlight/job/tasks/CompileShader.cpp"
    "src/starlight/job/tasks/BuildPipeline.cpp"
    "src/starlight/job/tasks/IOTask.cpp"
    "src/starlight/job/tasks/TransferTask.cpp"
    "src/starlight/job/TaskManager.cpp"
    "src/starlight/job/FrameScheduler.cpp"
    "src/starlight/core/device/StarDevice.cpp"
    "src/starlight/core/device/DeviceContext.cpp"
    "src/starlight/core/SystemContext.cpp"
    "src/starlight/core/RenderingInstance.cpp"
    "src/starlight/core/VulkanDispatch.cpp"
    "src/starlight/core/SwapChainSupportDetails.cpp"
    "src/starlight/core/graphics/shader/BasicIncluder.cpp"
    "src/starlight/policy/DefaultEngineInitPolicy.cpp"
    "src/starlight/policy/EngineExitAfterNumberOfFrames.cpp"
    "src/starlight/policy/DefaultEngineLoopPolicy.cpp"
    "src/starlight/policy/ListenForGetQueuePolicy.cpp"
    "src/starlight/policy/event/ListenFor.cpp"
    "src/starlight/common/entities/Light.cpp"
    "src/starlight/command/frames/GetFrameTracker.cpp" 
    "src/starlight/policy/command/ListenForGetFrameTracker.cpp"
    "src/starlight/policy/event/ListenForFrameComplete.cpp"
    "src/starlight/policy/event/ListenForPrepForNextFrame.cpp"
    "src/starlight/policy/event/ListenForManagerReservedMemoryUpdate.cpp"
    "src/starlight/core/graphics/GPUWorkSyncInfo.cpp" 
    "src/starlight/command/CreateLight.cpp" 
    "src/starlight/command/shader/CreateShader.cpp"
    "src/starlight/command/pipeline/CreatePipeline.cpp"
    "src/starlight/maker/texture/MakeTexture.cpp"
    "src/starlight/maker/texture/MakeTextureView.cpp"
    "src/starlight/maker/buffer/MakeBuffer.cpp"
    "src/starlight/service/PipelineCommandService.cpp"
    "src/starlight/policy/command/ListenForCreateLight.cpp" 
    "src/starlight/service/detail/scene_loader/LightReader.cpp" 
    "src/starlight/service/detail/scene_loader/ObjectReader.cpp"
    "src/starlight/service/detail/scene_loader/IEntityReader.cpp" 
    "src/starlight/service/detail/scene_loader/ObjectWriter.cpp"
    "src/starlight/service/detail/scene_loader/LightWriter.cpp"
    "src/starlight/common/io/JSONFileWriter.cpp"
    "src/starlight/common/entities/Light_json.cpp" 
    "src/starlight/core/json/glm_json.cpp"
    "src/starlight/event/PipelineReady.cpp"
    "src/starlight/core/waiter/one_shot/detail/CachedPipelinePayload.cpp" 
    "src/starlight/core/helper/star_object/ObjectHelpers.cpp" 
    "src/starlight/core/renderer/TimelineSynchronizer.cpp" 
    "src/starlight/debug/DebugPrimitives.cpp"
    "src/starlight/primitive/SquareObject.cpp"
    "src/starlight/primitive/SquareMeshBuilder.cpp"
    "src/starlight/primitive/CubeObject.cpp"
    "src/starlight/primitive/cube/MeshFactory.cpp"
    "src/starlight/primitive/cube/SolidColor.cpp"
    "src/starlight/primitive/cube/TextureColor.cpp"
    "src/starlight/setup/RenderResourceSetup.cpp"
    "src/starlight/material/InstanceColorMaterial.cpp"
     "src/starlight/common/buffers/TransferRequest_InstanceColorInfo.cpp")

set(${STARLIGHT_NAME}_TARGET_SOURCE ${${STARLIGHT_NAME}_SOURCE} PARENT_SCOPE)

set(${STARLIGHT_NAME}_HEADERS
    "include/starlight/StarEngine.hpp"
    "include/starlight/core/CommandSubmitter.hpp"
    "include/starlight/core/ShaderMacroDefinitions.hpp"
    "include/starlight/core/TypeErasedCallable.hpp"
    "include/starlight/core/WorkerPool.hpp"
    "include/starlight/core/helper/queue/QueueHelpers.hpp"
    "include/starlight/core/helper/command_buffer/CommandBufferHelpers.hpp"
    "include/starlight/core/helper/device/DeviceHelpers.hpp"
    "include/starlight/core/helper/material/MaterialHelpers.hpp"
    "include/starlight/core/helper/readiness_condition/ReadinessConditionHelpers.hpp"
    "include/starlight/core/helper/render_phase/RenderPhaseHelpers.hpp"
    "include/starlight/core/helper/resource/ResourceHelpers.hpp"
    "include/starlight/core/helper/star_mesh/StarMeshHelpers.hpp"
    "include/starlight/core/helper/star_object/StarObjectHelpers.hpp"
    "include/starlight/data_structure/dynamic/ThreadSharedObjectPool.hpp"
    "include/starlight/command/command_order/DeclareDependency.hpp"
    "include/starlight/command/command_order/DeclarePass.hpp"
    "include/starlight/command/command_order/TriggerPass.hpp"
    "include/starlight/command/command_order/GetPassInfo.hpp"
    "include/starlight/command/command_order/ForceCPURecordingWait.hpp"
    "include/starlight/command/CreateObject.hpp"
    "include/starlight/command/detail/create_object/ObjectLoader.hpp"
    "include/starlight/command/detail/create_object/FromObjFileLoader.hpp"
    "include/starlight/command/detail/create_object/DeferredObjCreation.hpp"
    "include/starlight/command/SaveSceneState.hpp"
    "include/starlight/command/FileIO/WriteToFile.hpp"
    "include/starlight/command/FileIO/ReadFromFile.hpp"
    "include/starlight/command/FileIO/GetPath.hpp"
    "include/starlight/util/io/SearchPolicy.hpp"
    "include/starlight/util/io/PathResolver.hpp"
    "include/starlight/util/io/IOError.hpp"
    "include/starlight/util/io/ReadPng.hpp"
    "include/starlight/util/io/ReadExr.hpp"
    "include/starlight/util/io/ImageLoadException.hpp"
    "include/starlight/util/io/ImageParseException.hpp"
    "include/starlight/command/task_scheduler/SubmitTask.hpp"
    "include/starlight/command/GetScreenCaptureSyncInfo.hpp"
    "include/starlight/command/headless_render_result_write/GetFileNameForFrame.hpp"
    "include/starlight/command/headless_render_result_write/GetSetOutputDir.hpp"
    "include/starlight/core/logging/LoggingFactory.hpp"
    "include/starlight/core/logging/LoggerFileBackend.hpp"
    "include/starlight/core/renderer/RenderPhaseConfig.hpp"
    "include/starlight/core/renderer/FrameData.hpp"
    "include/starlight/core/renderer/RenderTargets.hpp"
    "include/starlight/core/renderer/RendererBase.hpp"
    "include/starlight/core/renderer/IRenderPhaseProvider.hpp"
    "include/starlight/core/renderer/RenderPhase.hpp"
    "include/starlight/core/renderer/DefaultRenderPhase.hpp"
    "include/starlight/core/renderer/DefaultRenderPhaseProvider.hpp"
    "include/starlight/core/renderer/HeadlessRenderPhase.hpp"
    "include/starlight/core/renderer/HeadlessRenderPhaseProvider.hpp"
    "include/starlight/core/renderer/RenderingTargetInfo.hpp"
    "include/starlight/core/renderer/RenderingContext.hpp"
    "include/starlight/core/renderer/CaptureCapableRenderer.hpp"
    "include/starlight/core/renderer/EdgeSubmission.hpp"
    "include/starlight/core/renderer/RenderPhaseHelpers.hpp"
    "include/starlight/core/condition/RegisterTransferWait.hpp"
    "include/starlight/core/condition/Condition.hpp"
    "include/starlight/core/condition/ConditionHandler.hpp"
    "include/starlight/core/condition/ConditionStateReport.hpp"
    "include/starlight/core/condition/ReadinessCondition.hpp"
    "include/starlight/core/condition/GpuTimelineWait.hpp"
    "include/starlight/common/ThreadSharedResource.hpp"
    "include/starlight/common/Compiler.hpp"
    "include/starlight/common/materials/BumpMaterial.hpp"
    "include/starlight/common/materials/VertColorMaterial.hpp"
    "include/starlight/common/materials/TextureMaterial.hpp"
    "include/starlight/object/BasicObject.hpp"
    "include/starlight/common/buffers/TransferRequest_GlobalInfo.hpp"
    "include/starlight/common/buffers/TransferRequest_InstanceModelInfo.hpp"
    "include/starlight/common/buffers/TransferRequest_InstanceNormalInfo.hpp"
    "include/starlight/common/buffers/TransferRequest_IndicesInfo.hpp"
    "include/starlight/common/buffers/TransferRequest_LightInfo.hpp"
    "include/starlight/common/buffers/TransferRequest_LightList.hpp"
    "include/starlight/common/buffers/TransferRequest_VertInfo.hpp"
    "include/starlight/common/textures/TransferRequest_TextureFile.hpp"
    "include/starlight/common/textures/TransferRequest_CompressedTextureFile.hpp"
    "include/starlight/common/textures/TransferRequest_TextureData.hpp"
    "include/starlight/common/textures/SharedCompressedTexture.hpp"
    "include/starlight/common/controllers/ManagerController_RenderResource_GlobalInfo.hpp"
    "include/starlight/common/controllers/ManagerController_RenderResource_InstanceModelInfo.hpp"
    "include/starlight/common/controllers/ManagerController_RenderResource_InstanceNormalInfo.hpp"
    "include/starlight/common/controllers/ManagerController_RenderResource_LightInfo.hpp"
    "include/starlight/common/controllers/ManagerController_RenderResource_LightList.hpp"
    "include/starlight/virtual/ModulePlug/ManagerPlug.hpp"
    "include/starlight/virtual/StarScene.hpp"
    "include/starlight/virtual/StarMesh.hpp"
    "include/starlight/virtual/StarCamera.hpp"
    "include/starlight/virtual/StarMaterial.hpp"
    "include/starlight/material/IMaterialProvider.hpp"
    "include/starlight/material/MaterialProvider.hpp"
    "include/starlight/command/material/MakeMaterial.hpp"
    "include/starlight/virtual/StarPipeline.hpp"
    "include/starlight/virtual/TransferRequest_Texture.hpp"
    "include/starlight/virtual/TransferRequest_Buffer.hpp"
    "include/starlight/virtual/TransferRequest_Memory.hpp"
    "include/starlight/virtual/ManagerController_Controller.hpp"
    "include/starlight/virtual/ManagerController_RenderResource_Buffer.hpp"
    "include/starlight/virtual/ManagerController_RenderResource_Texture.hpp"
    "include/starlight/wrappers/graphics/StarDescriptorBuilders.hpp"
    "include/starlight/wrappers/graphics/StarGraphicsPipeline.hpp"
    "include/starlight/wrappers/graphics/StarComputePipeline.hpp"
    "include/starlight/wrappers/graphics/StarRenderPass.hpp"
    "include/starlight/wrappers/graphics/StarCommandBuffer.hpp"
    "include/starlight/wrappers/graphics/StarShaderInfo.hpp"
    "include/starlight/wrappers/graphics/StarQueueFamily.hpp"
    "include/starlight/wrappers/graphics/StarQueue.hpp"
    "include/starlight/wrappers/graphics/StarCommandPool.hpp"
    "include/starlight/wrappers/Allocator.hpp"
    "include/starlight/wrappers/graphics/QueueFamilyIndices.hpp"
    "include/starlight/wrappers/graphics/StarPipelineConstants.hpp"
    "include/starlight/core/device/managers/ManagerBase.hpp"
    "include/starlight/core/device/managers/ManagerCommandBuffer.hpp"
    "include/starlight/core/device/managers/Shader.hpp"
    "include/starlight/core/device/managers/Pipeline.hpp"
    "include/starlight/core/device/managers/Manager.hpp"
    "include/starlight/core/device/managers/TaskCreatedResourceManager.hpp"
    "include/starlight/core/device/managers/ManagerEventBusTies.hpp"
    "include/starlight/core/device/managers/Semaphore.hpp"
    "include/starlight/core/device/managers/Fence.hpp"
    "include/starlight/core/device/managers/GraphicsContainer.hpp"
    "include/starlight/core/device/managers/DescriptorPool.hpp"
    "include/starlight/core/device/managers/Image.hpp"
    "include/starlight/core/device/managers/Buffer.hpp"
    "include/starlight/core/device/managers/Queue.hpp"
    "include/starlight/core/device/system/event/ShaderCompiled.hpp"
    "include/starlight/core/device/system/event/ManagerRequest.hpp"
    "include/starlight/event/ConsumeDescriptorRequests.hpp"
    "include/starlight/event/EnginePhaseComplete.hpp"
    "include/starlight/event/TriggerScreenshot.hpp"
    "include/starlight/event/RenderReadyForFinalization.hpp"
    "include/starlight/event/PrepForNextFrame.hpp"
    "include/starlight/event/FrameComplete.hpp"
    "include/starlight/event/RegisterMainGraphicsRenderer.hpp"
    "include/starlight/event/StartOfNextFrame.hpp"
    "include/starlight/event/ManagerReservedMemoryUpdate.hpp"
    "include/starlight/event/MaterialSwapRolledBack.hpp"
    "include/starlight/event/MaterialSwapCommitted.hpp"
    "include/starlight/event/material_swap/SwapResultView.hpp"
    "include/starlight/exception/SwapException.hpp"
    "include/starlight/event/GetQueue.hpp"
    "include/starlight/event/DescriptorPoolReady.hpp"
    "include/starlight/policy/command/ListenFor.hpp"
    "include/starlight/policy/command/ListenForCreateObject.hpp"
    "include/starlight/policy/command/ListenForSaveSceneState.hpp"
    "include/starlight/policy/command/ListenForGetScreenCaptureSyncInfo.hpp"
    "include/starlight/policy/ListenForFrameCompletePolicy.hpp"
    "include/starlight/policy/ListenForPrepForNextFramePolicy.hpp"
    "include/starlight/policy/ListenForEnginePhaseCompletePolicy.hpp"
    "include/starlight/policy/ListenForRegisterMainGraphicsRendererPolicy.hpp"
    "include/starlight/policy/ListenForStartOfNextFramePolicy.hpp"
    "include/starlight/policy/ListenForGetQueuePolicy.hpp"
    "include/starlight/core/graphics/shader/BasicIncluder.hpp"
    "include/starlight/service/Service.hpp"
    "include/starlight/service/LibraryStore.hpp"
    "include/starlight/service/SceneLoaderService.hpp"
    "include/starlight/service/detail/scene_loader/SceneObjectTracker.hpp"
    "include/starlight/service/detail/material/SwapRetirements.hpp"
    "include/starlight/service/FrameInFlightControllerService.hpp"
    "include/starlight/service/ScreenCapture.hpp"
    "include/starlight/service/detail/screen_capture/WorkerControllerPolicies.hpp"
    "include/starlight/service/detail/screen_capture/CreateDependenciesPolicies.hpp"
    "include/starlight/service/detail/screen_capture/CopyDirectorPolicy.hpp"
    "include/starlight/service/detail/screen_capture/CalleeRenderDependencies.hpp"
    "include/starlight/service/detail/screen_capture/DeviceInfo.hpp"
    "include/starlight/service/detail/screen_capture/GPUSynchronizationInfo.hpp"
    "include/starlight/service/detail/screen_capture/CopyPlan.hpp"
    "include/starlight/service/detail/screen_capture/PerExtentResources.hpp"
    "include/starlight/service/detail/screen_capture/CopyResourcesContainer.hpp"
    "include/starlight/service/detail/screen_capture/Common.hpp"
    "include/starlight/service/detail/screen_capture/CopyCmdPolicy.hpp"
    "include/starlight/service/detail/screen_capture/ExecuteCmdBuffer.hpp"
    "include/starlight/service/QueueManagerService.hpp"
    "include/starlight/service/detail/queue_ownership/QueueOwnershipTracker.hpp"
    "include/starlight/service/InitParameters.hpp"
    "include/starlight/service/HeadlessRenderResultWriteService.hpp"
    "include/starlight/service/IOService.hpp"
    "include/starlight/service/CommandOrderService.hpp"
    "include/starlight/service/EngineServices.hpp"
    "include/starlight/service/EngineServicesFactory.hpp"
    "include/starlight/service/TaskSchedulerService.hpp"
    "include/starlight/service/ShaderService.hpp"
    "include/starlight/service/TransferService.hpp"
    "include/starlight/service/TransferServiceConfig.hpp"
    "include/starlight/ShaderResolver.hpp"
    "include/starlight/command/shader/ShaderBuildRequest.hpp"
    "include/starlight/command/shader/CreateShader.hpp"
    "include/starlight/command/pipeline/CreatePipeline.hpp"
    "include/starlight/maker/texture/MakeTexture.hpp"
    "include/starlight/maker/texture/MakeTextureView.hpp"
    "include/starlight/maker/buffer/MakeBuffer.hpp"
    "include/starlight/policy/command/ListenForCreateShader.hpp"
    "include/starlight/policy/command/ListenForCreatePipeline.hpp"
    "include/starlight/service/PipelineCommandService.hpp"
    "include/starlight/service/detail/command_order/EdgeDescription.hpp"
    "include/starlight/service/detail/command_order/TriggerDescription.hpp"
    "include/starlight/core/waiter/sync_renderer/Factory.hpp"
    "include/starlight/core/waiter/sync_renderer/SyncTargetRendererTimeline.hpp"
    "include/starlight/core/waiter/sync_renderer/SyncTargetRendererBinary.hpp"
    "include/starlight/core/waiter/sync_renderer/SyncTargetRenderer.hpp"
    "include/starlight/core/waiter/one_shot/GenericEvent.hpp"
    "include/starlight/managers/ManagerRenderResource.hpp"
    "include/starlight/systems/StarRenderGroup.hpp"
    "include/starlight/core/actions/SwapMaterialAction.hpp"
    "include/starlight/internals/CommandBufferContainer.hpp"
    "include/starlight/internals/PreRecordActions.hpp"
    "include/starlight/internals/RecordingReadinessGate.hpp"
    "include/starlight/internals/OneTimeCommandBufferSynchronizer.hpp"
    "include/starlight/virtual/StarEntity.hpp"
    "include/starlight/wrappers/graphics/StarTextures/FormatInfo.hpp"
    "include/starlight/wrappers/graphics/StarTextures/Texture.hpp"
    "include/starlight/wrappers/graphics/StarTextures/TextureView.hpp"
    "include/starlight/factory/TextureFactory.hpp"
    "include/starlight/factory/BufferFactory.hpp"
    "include/starlight/wrappers/graphics/policies/GenericImageCreateAllocatePolicy.hpp"
    "include/starlight/wrappers/graphics/policies/GenericBufferCreateAllocatePolicy.hpp"
    "include/starlight/wrappers/graphics/policies/SubmitDescriptorRequestsPolicy.hpp"
    "include/starlight/core/waiter/one_shot/CreateDescriptorsOnEventPolicy.hpp"
    "include/starlight/wrappers/graphics/StarTextures/Resources.hpp"
    "include/starlight/wrappers/graphics/StarTextures/AllocatedResources.hpp"
    "include/starlight/wrappers/graphics/StarBuffers/Buffer.hpp"
    "include/starlight/wrappers/graphics/StarBuffers/Resources.hpp"
    "include/starlight/job/TransferWorker.hpp"
    "include/starlight/job/worker/DefaultWorker.hpp"
    "include/starlight/job/worker/Worker.hpp"
    "include/starlight/job/worker/detail/default_worker/BusyWaitTaskHandlingPolicy.hpp"
    "include/starlight/job/worker/detail/default_worker/SleepWaitTaskHandlingPolicy.hpp"
    "include/starlight/job/TaskContainer.hpp"
    "include/starlight/job/complete_tasks/CompleteTask.hpp"
    "include/starlight/job/complete_tasks/BuildPipeline.hpp"
    "include/starlight/job/complete_tasks/CompileShader.hpp"
    "include/starlight/job/tasks/Task.hpp"
    "include/starlight/job/tasks/TaskFactory.hpp"
    "include/starlight/job/tasks/WriteImageToDisk.hpp"
    "include/starlight/job/tasks/actions/ImageDataTypes.hpp"
    "include/starlight/job/tasks/actions/WriteImageActions.hpp"
     "include/starlight/job/tasks/actions/WritePngImageAction.hpp"
     "include/starlight/job/tasks/actions/WritePngMaskAction.hpp"
     "include/starlight/job/tasks/actions/WriteTiffImageAction.hpp"
    "include/starlight/job/tasks/CompileShader.hpp"
    "include/starlight/job/tasks/CompileShaderResult.hpp"
    "include/starlight/job/tasks/BuildPipeline.hpp"
    "include/starlight/job/tasks/IOTask.hpp"
    "include/starlight/job/tasks/TransferTask.hpp"
    "include/starlight/job/worker/detail/default_worker/BusyWaitTransferTaskHandlingPolicy.hpp"
    "include/starlight/job/worker/detail/default_worker/SpinWaitTaskHandlingPolicy.hpp"
    "include/starlight/job/TaskManager.hpp"
    "include/starlight/job/FrameScheduler.hpp"
    "include/starlight/core/HandleContainer.hpp"
    "include/starlight/core/MappedHandleContainer.hpp"
    "include/starlight/core/LinearHandleContainer.hpp"
    "include/starlight/core/ManagedHandleContainer.hpp"
    "include/starlight/core/device/StarDevice.hpp"
    "include/starlight/core/device/IStartupDeviceRequirementsProvider.hpp"
    "include/starlight/core/device/DeviceContext.hpp"
    "include/starlight/core/SystemContext.hpp"
    "include/starlight/core/RenderingInstance.hpp"
    "include/starlight/core/VulkanDispatch.hpp"
    "include/starlight/core/SwapChainSupportDetails.hpp"
    "include/starlight/policy/DefaultEngineInitPolicy.hpp"
    "include/starlight/policy/EngineExitAfterNumberOfFrames.hpp"
    "include/starlight/policy/DefaultEngineLoopPolicy.hpp"
    "include/starlight/policy/ListenForRenderReadyForFinalization.hpp"
    "include/starlight/policy/event/ListenFor.hpp"
    "include/starlight/policy/event/ListenForManagerReservedMemoryUpdate.hpp"
    "include/starlight/policy/event/ListenForMaterialSwapRolledBack.hpp"
    "include/starlight/policy/event/ListenForMaterialSwapCommitted.hpp"
    "include/starlight/core/Exceptions.hpp"
    "include/starlight/core/ExceptionsFactory.hpp"
    "include/starlight/setup/RenderResourceSetup.hpp"
    "include/starlight/common/entities/Light.hpp"
    #header only
    "include/starlight/util/log/PhysicalDeviceLogging.hpp"
    "include/starlight/virtual/StarShader.hpp"
    "include/starlight/enums/Enums.hpp"
    "include/starlight/structs/LightBufferObject.hpp"
    "include/starlight/structs/Vertex.hpp"
    "include/starlight/structs/Color.hpp"
    "include/starlight/structs/ImageFileInfo.hpp"
    "include/starlight/structs/PngData.hpp"
    "include/starlight/structs/ExrData.hpp"
    "include/starlight/structs/Ray.hpp"
    "include/starlight/structs/QueueFamilyOwnership.hpp"
    "include/starlight/structs/MaterialSwapCommitInfo.hpp"
    "include/starlight/templates/StarApplication.hpp"
    "include/starlight/templates/StarResourceContainer.hpp"
    "include/starlight/templates/FileResourceManager.hpp"
    "include/starlight/templates/FileResourceContainer.hpp"
    "include/starlight/common/ConfigFile.hpp"
    "include/starlight/common/helpers/FileHelpers.hpp"
    "include/starlight/common/helpers/Time.hpp"
    "include/starlight/common/VulkanVertex.hpp"
)
set(${STARLIGHT_NAME}_TARGET_HEADERS ${${STARLIGHT_NAME}_HEADERS} PARENT_SCOPE)

add_library(${STARLIGHT_NAME} STATIC "${${STARLIGHT_NAME}_SOURCE};${${STARLIGHT_NAME}_HEADERS}")

set(${STARLIGHT_NAME}_INCLUDE_DIRS
    "include/starlight/"
    "include/starlight/util/"
    "include/starlight/virtual/"
    "include/starlight/internals"
    "include/starlight/virtual/ModulePlug/"
    "include/starlight/wrappers/"
    "include/starlight/wrappers/graphics/"
    "include/starlight/structs/"
    "include/starlight/enums/"
    "include/starlight/templates/"
    "include/starlight/managers/"
    "include/starlight/common/"
    "include/starlight/common/entities/"
    "include/starlight/common/materials/"
    "include/starlight/common/helpers/"
    "include/starlight/common/objects/"
    "include/starlight/common/buffers/"
    "include/starlight/common/textures"
    "include/starlight/common/controllers/"
    "include/starlight/builders/"
    "include/starlight/controllers/"
    "include/starlight/modules/"
    "include/starlight/systems/"
    "include/starlight/structs/"
    "include/starlight/renderers/" 
    "include/starlight/job/"
    "include/starlight/core/"
)

# Shared, generated precompiled header (Vulkan + common libs).
# Other targets add their own PCH from the same generated source via:
#     if(COMMAND star_add_pch)
#         star_add_pch(<target>)
#     endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/StarVulkanPch.cmake")
star_add_pch(${STARLIGHT_NAME})

target_link_libraries(${STARLIGHT_NAME}
    PUBLIC
        Starlight::starlight_common
        nlohmann_json::nlohmann_json
        Vulkan::Vulkan
        shaderc_combined
        GPUOpen::VulkanMemoryAllocator
        unofficial::tinyexr::tinyexr
        Boost::container
    PRIVATE
        SPIRV-Tools
        tinyobjloader::tinyobjloader
        Boost::log
        Boost::log_setup
        Boost::thread
        Boost::filesystem
        ${CMAKE_DL_LIBS}
        KTX::ktx
        absl::hash
        TIFF::TIFF
)

set(${STARLIGHT_NAME}_TARGET_INCLUDE_DIRS ${${STARLIGHT_NAME}_INCLUDE_DIRS} PARENT_SCOPE)

target_include_directories(${STARLIGHT_NAME}
    PUBLIC
        # --- Build interface (source-tree paths) ---
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/virtual>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/internals>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/virtual/ModulePlug>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/wrappers>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/wrappers/graphics>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/structs>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/enums>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/templates>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/managers>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/common>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/core>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/common/objects>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/common/buffers>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/common/entities>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/common/controllers>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/job>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/systems>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/common/materials>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/common/textures>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/starlight/common/helpers>
        # --- Install interface (install-tree paths) ---
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${libshaderc_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${glm_SOURCE_DIR}>
        $<BUILD_INTERFACE:${Stb_INCLUDE_DIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

if (MSVC)
    target_compile_options(${STARLIGHT_NAME} PRIVATE
        /bigobj
        /Zc:__cplusplus
    )
endif()

# Vulkan uses NDC depth in [0,1]. Force GLM's projection helpers (ortho/perspective) to use this range
target_compile_definitions(${STARLIGHT_NAME} PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE)
target_compile_definitions(${STARLIGHT_NAME} PUBLIC VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1)

find_program(CPPCHECK_EXECUTABLE cppcheck)
if (CPPCHECK_EXECUTABLE)
	set(CPPCHECK_FILES "")
    set(CPPCHECK_INCLUDES "")

	foreach(FILE "${${STARLIGHT_NAME}_SOURCE}")
		file(TO_CMAKE_PATH "${FILE}" UNIX_PATH)
    list(APPEND CPPCHECK_FILES "${UNIX_PATH}")
	endforeach()

    foreach(DIR ${${STARLIGHT_NAME}_INCLUDE_DIRS})
        list(APPEND CPPCHECK_INCLUDES "-I" "${CMAKE_CURRENT_SOURCE_DIR}/${DIR}")
    endforeach()

	add_custom_target("${STARLIGHT_NAME}_cppcheck"
		COMMAND ${CPPCHECK_EXECUTABLE} 
			--enable=all 
            --suppress=missingIncludeSystem
			-q
			--inline-suppr
			--language=c++
			--std=c++20
			--template=gcc
            ${CPPCHECK_INCLUDES}
			${CPPCHECK_FILES}
		WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
		COMMENT "Running Cppcheck"
		VERBATIM
	)

	add_dependencies("${STARLIGHT_NAME}_cppcheck" ${CMAKE_PROJECT_NAME})
endif()

set_target_properties(${STARLIGHT_NAME} PROPERTIES 
    DEBUG_POSTFIX "d"
)

add_library(Starlight::starlight ALIAS starlight)

include(GNUInstallDirs)

install(TARGETS ${STARLIGHT_NAME} shaderc_combined
    EXPORT starlightTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}   # .dll/.so with runtime on Windows
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}   # .so/.dylib
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}   # .a/.lib
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

# Install your public headers under include/starlight/ (adjust if you want a different prefix)

# Install the whole include directory so the same subfolders exist:
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        FILES_MATCHING PATTERN "*.h" PATTERN)

# ship the vendored headers so install-tree consumers can resolve the include.
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/extern/shaderc/libshaderc/include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")

include(CMakePackageConfigHelpers)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/starlightConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/starlightConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/starlight
    PATH_VARS CMAKE_INSTALL_LIBDIR CMAKE_INSTALL_INCLUDEDIR
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/starlightConfigVersion.cmake
    VERSION 1.0.0
    COMPATIBILITY AnyNewerVersion
)

install(EXPORT starlightTargets
    FILE starlightTargets.cmake
    NAMESPACE Starlight::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/starlight
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/starlightConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/starlightConfigVersion.cmake
       DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/starlight
)

if(STARLIGHT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

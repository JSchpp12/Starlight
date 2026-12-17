#include "StarRenderPass.hpp"

star::StarRenderPass::~StarRenderPass() {
	m_device.getVulkanDevice().destroyRenderPass(m_renderPass); 
}
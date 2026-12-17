#include "ManagerPlug.hpp"

#include <stdexcept>

star::Handle& star::ManagerPlug::getHandle() const
{
	if (!this->m_handle)
		throw std::runtime_error("Handle requested but not yet available");

	return *this->m_handle;
}

void star::ManagerPlug::setHandle(const Handle& resource)
{
	if (this->m_handle)
		throw std::runtime_error("Handle registration called but a m_handle has already been registered");

	this->m_handle = std::make_unique<Handle>(resource);
}

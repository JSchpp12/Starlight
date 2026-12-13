#pragma once

namespace star::core
{
/// @brief Installs a std::terminate handler that logs any uncaught exception before
void install_terminate_handler();
} // namespace star::core

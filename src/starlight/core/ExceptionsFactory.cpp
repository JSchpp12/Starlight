#include "core/ExceptionsFactory.hpp"

#include "core/logging/LoggingFactory.hpp"

#include <boost/log/core.hpp>

#include <cstdlib>
#include <exception>

namespace star::core
{
void install_terminate_handler()
{
    std::set_terminate([] {
        try
        {
            if (auto ep = std::current_exception())
            {
                std::rethrow_exception(ep);
            }
            logging::fatal("std::terminate called without active exception");
        }
        catch (const std::exception &e)
        {
            logging::fatal("Uncaught exception: ", e.what());
        }
        catch (...)
        {
            logging::fatal("Uncaught non-std exception");
        }
        // Ensure logs are flushed if you use async sinks
        boost::log::core::get()->flush();
        std::abort();
    });
}
} // namespace star::core

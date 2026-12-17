#pragma once 

#include <star_common/Handle.hpp>

#include <stdexcept>
#include <string> 
#include <memory>
#include <map>
#include <vector> 

namespace star {
    template<typename T>
    class StarResourceContainer {
    public:
        virtual ~StarResourceContainer() {};

        virtual size_t size() {
            return this->m_container.size();
        }

        virtual Handle add(std::unique_ptr<T> resource) {
            Handle newHandle;
            newHandle.id = m_container.size();
            this->m_container.push_back(std::move(resource));
            return newHandle;
        }

        virtual T& get(const Handle& handle) {
            if (handle.id < m_container.size()) {
                return *m_container[handle.id];
            }
            else {
                throw std::runtime_error("Requested a resource that is outside the range of the m_container");
            }
        }

    protected:
        std::vector<std::unique_ptr<T>> m_container;

    private:

    };
}
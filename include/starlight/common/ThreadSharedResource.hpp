#pragma once

#include <boost/thread/mutex.hpp>

namespace star{
    template<typename T>
    class ThreadSharedResource{
        public:
        ThreadSharedResource(T* resource = nullptr) : m_resource(resource){}; 

        virtual ~ThreadSharedResource(){
            this->m_resource = nullptr;
        }

        void giveMeResource(boost::unique_lock<boost::mutex>& lock, T*& inResource){
            lock = boost::unique_lock<boost::mutex>(this->m_mutex); 

            if (this->m_resource != nullptr)
                inResource = this->m_resource; 
        }

        protected:
        T* m_resource = nullptr;
        boost::mutex m_mutex = boost::mutex();
    };
}
#pragma once

#include "TaskContainer.hpp"
#include "logging/LoggingFactory.hpp"

#include <boost/atomic/atomic.hpp>
#include <boost/thread.hpp>

#include <cstdint>
#include <sstream>
#include <string_view>

namespace star::job::worker::default_worker
{
template <typename TTask, size_t TQueueSize> class BusyWaitTaskHandlingPolicy
{
  public:
    void setTaskTypeTag(uint16_t taskTypeTag) noexcept
    {
        m_taskTypeTag = taskTypeTag;
    }

    uint16_t getTaskTypeTag() const noexcept
    {
        return m_taskTypeTag;
    }
    BusyWaitTaskHandlingPolicy()
        : m_waitForWorkToFinishBeforeExiting(false), m_shouldRun(std::make_shared<boost::atomic<bool>>())
    {
    }

    explicit BusyWaitTaskHandlingPolicy(bool waitForWorkToFinishBeforeExiting)
        : m_waitForWorkToFinishBeforeExiting(waitForWorkToFinishBeforeExiting),
          m_shouldRun(std::make_shared<boost::atomic<bool>>())
    {
    }
    BusyWaitTaskHandlingPolicy(const BusyWaitTaskHandlingPolicy &&) = delete;
    BusyWaitTaskHandlingPolicy &operator=(const BusyWaitTaskHandlingPolicy &&) = delete;
    BusyWaitTaskHandlingPolicy(BusyWaitTaskHandlingPolicy &&) = default;
    BusyWaitTaskHandlingPolicy &operator=(BusyWaitTaskHandlingPolicy &&) = default;
    virtual ~BusyWaitTaskHandlingPolicy()
    {
        if (m_thread.joinable())
        {
            stopThread();
        }
    };

    void init(std::string workerName, TaskContainer<complete_tasks::CompleteTask, 128> *completeMessages)
    {
        m_workerName = std::move(workerName);
        m_completeMessages = completeMessages;

        startThread();
    }

    virtual void queueTask(void *task)
    {
        if (!m_thread.joinable())
            STAR_THROW("Attempted to queue task for worker which has stopped or is not running");

        TTask *typedTask = static_cast<TTask *>(task);
        m_tasks->queueTaskBlocking(std::move(*typedTask));
    }

    virtual bool isTaskQueueFull(const void *task) const noexcept
    {
        if (!m_thread.joinable())
        {
            star::core::logging::warning(
                "Attempted to get queue information for worker which has stopped or is not running");
            return true;
        }

        return m_tasks->isFull();
    }

    void cleanup()
    {
        stopThread();
    }

  protected:
    bool m_waitForWorkToFinishBeforeExiting = false;
    std::shared_ptr<boost::atomic<bool>> m_shouldRun = nullptr;
    std::shared_ptr<job::TaskContainer<TTask, TQueueSize>> m_tasks = nullptr;
    TaskContainer<complete_tasks::CompleteTask, 128> *m_completeMessages = nullptr;
    boost::thread m_thread;
    std::string m_workerName;
    uint16_t m_taskTypeTag{0};

    void startThread()
    {
        try
        {
            m_shouldRun->store(true);
            m_tasks = std::make_shared<job::TaskContainer<TTask, TQueueSize>>();
            m_thread = boost::thread([this, tasks = m_tasks]() { threadFunction(); });
        }
        catch (const std::exception &e)
        {
            std::ostringstream oss;
            oss << "Thread exception: " << e.what();
            star::core::logging::error(oss.str());
            return;
        }
        catch (...)
        {
            star::core::logging::fatal("An unknown and unhandled exception was encountered. Thread will now exit.");
            return;
        }
    }

    virtual void stopThread()
    {
        m_shouldRun->store(false);
        if (m_thread.joinable())
            m_thread.join();
    }

    virtual void wait()
    {
        boost::this_thread::sleep_for(boost::chrono::milliseconds(2));
    }

    void threadFunction()
    {
        logStart(m_workerName);

        while (true)
        {
            std::optional<TTask> task = m_tasks->getQueuedTask();

            if (task.has_value())
            {
                task.value().run();

                auto message = task.value().getCompleteMessage();
                if (message.has_value())
                {
                    m_completeMessages->queueTask(std::move(message.value()));
                }
            }
            else
            {
                wait();
            }

            if (!m_shouldRun->load())
            {
                if (!m_waitForWorkToFinishBeforeExiting || m_tasks->empty())
                {
                    break;
                }
            }
        }

        logStop(m_workerName);
    }

    static void writeLog(std::string_view workerName, boost::log::trivial::severity_level level, std::string message)
    {
        std::ostringstream oss;
        oss << workerName << " - " << message;

        core::logging::log(std::move(level), oss.str());
    }

    static void logStart(std::string_view workerName)
    {
        writeLog(workerName, boost::log::trivial::info, "Beginning Work");
    }

    static void logStop(std::string_view workerName)
    {
        writeLog(workerName, boost::log::trivial::info, "Exiting");
    }
};
} // namespace star::job::worker::default_worker
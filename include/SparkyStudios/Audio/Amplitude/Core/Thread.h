// Copyright (c) 2021-present Sparky Studios. All rights reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

#ifndef _AM_CORE_THREAD_H
#define _AM_CORE_THREAD_H

#include <atomic>
#include <condition_variable>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief The AmThreadFunction signature is used to create threads.
     *
     * @ingroup core
     */
    typedef void (*AmThreadFunction)(AmVoidPtr param);

    typedef AmVoidPtr AmThreadHandle;
    typedef AmUInt64 AmThreadID;

    /**
     * @brief The scheduling priority of a thread.
     *
     * @ingroup core
     */
    enum class eThreadPriority : AmUInt8
    {
        /// The default priority of the platform.
        Normal,

        /// A priority slightly above the default, for threads that feed the audio device.
        AboveNormal,
    };

    namespace Thread
    {
        /**
         * @brief Creates a new thread.
         *
         * @param[in] threadFunction The function to run in the thread.
         * @param[in] parameter An optional shared data to pass to the thread
         *
         * @ingroup core
         */
        AM_API_PUBLIC AmThreadHandle CreateThread(AmThreadFunction threadFunction, AmVoidPtr parameter = nullptr);

        /**
         * @brief Makes the calling thread sleep for the given number of milliseconds.
         *
         * @param[in] milliseconds The amount of time the calling thread should sleep.
         *
         * @ingroup core
         */
        AM_API_PUBLIC void Sleep(AmInt32 milliseconds);

        /**
         * @brief Waits for the given thread to stop.
         *
         * @param[in] thread The handle of the thread to wait.
         *
         * @ingroup core
         */
        AM_API_PUBLIC void Wait(AmThreadHandle& thread);

        /**
         * @brief Detaches the given thread without waiting for it.
         *
         * The thread keeps running until its function returns, then releases its own resources
         * automatically. After this call the handle is invalid, and the thread can no longer
         * be waited on nor have its exit code queried.
         *
         * Use this only when the thread is guaranteed to stop on its own. If the thread touches
         * state that the caller is about to destroy, use @ref Wait instead, since detaching gives no
         * guarantee about when the thread actually finishes.
         *
         * @param[in] thread The handle of the thread to detach. Set to @c nullptr on return.
         *
         * @ingroup core
         */
        AM_API_PUBLIC void Release(AmThreadHandle& thread);

        /**
         * @brief Forcibly kills the given thread and waits for it to be gone.
         *
         * This is a last resort for threads that refuse to stop on their own. It skips C++ stack
         * unwinding, so destructors for locals in every frame of the thread are not run, thread-local
         * destructors are not run, and any lock or resource the thread holds is leaked or left
         * inconsistent. On Windows, thread-local CRT state may not be flushed either.
         *
         * Prefer signalling the thread to stop and calling @ref Wait. Only use this when the thread
         * cannot be given a way to stop, for example because its function is not under your control.
         *
         * @warning On Windows and Android, a thread killed before it returns does not release the
         * bookkeeping allocated for it, which is retained by the IO memory pool rather than reclaimed.
         *
         * @param[in] thread The handle of the thread to terminate. Set to @c nullptr on return.
         *
         * @ingroup core
         */
        AM_API_PUBLIC void Terminate(AmThreadHandle& thread);

        /**
         * @brief Gets the total execution time in milliseconds for the calling thread.
         *
         * @ingroup core
         */
        AM_API_PUBLIC AmUInt64 GetTimeMillis();

        /**
         * @brief Gets the handle of the calling thread.
         *
         * @ingroup core
         */
        AM_API_PUBLIC AmThreadID GetCurrentThreadId();

        /**
         * @brief Sets the scheduling priority of the calling thread.
         *
         * Best effort; returns @c false when the OS refuses it (for example without privileges). Applies to the calling thread.
         *
         * @param[in] priority The priority to request.
         *
         * @return @c true if the OS accepted the priority, @c false otherwise.
         *
         * @ingroup core
         */
        AM_API_PUBLIC bool SetCurrentThreadPriority(eThreadPriority priority);

        /**
         * @brief Gets the number of hardware CPU.
         *
         * @ingroup core
         */
        AM_API_PUBLIC AmUInt32 GetCPUCount();

        /**
         * @brief Base class for pool tasks.
         *
         * @ingroup core
         */
        class AM_API_PUBLIC PoolTask
        {
        public:
            /**
             * @brief Default destructor.
             */
            virtual ~PoolTask() = default;

            /**
             * @brief Main pool task execution function.
             *
             * When this task is picked by the pool scheduler, this method
             * will be called to execute the task.
             */
            virtual void Work() = 0;

            /**
             * @brief Checks if the task is ready to be picked by the pool scheduler.
             *
             * @return @c true if the task is ready, @c false otherwise.
             */
            virtual bool Ready();
        };

        /**
         * @brief A class representing a task executed within a pool, which allows awaiting its completion.
         *
         * The AwaitablePoolTask class inherits from PoolTask and provides extended functionality
         * allowing asynchronous execution via an AwaitableWork function and synchronous waiting
         * for task completion using the Await methods.
         *
         * A task is meant to be added to a pool once: after its first execution, the Await methods
         * no longer wait.
         *
         * @ingroup core
         */
        class AM_API_PUBLIC AwaitablePoolTask : public PoolTask
        {
        public:
            /**
             * @brief Default constructor.
             */
            AwaitablePoolTask();

            /**
             * @brief Default destructor.
             */
            ~AwaitablePoolTask() override = default;

            /**
             * @inherit
             */
            void Work() final;

            /**
             * @brief Pool task execution function that can be awaited.
             */
            virtual void AwaitableWork() = 0;

            /**
             * @brief Makes the calling thread wait for this task to finish.
             *
             * Returns at once when the task has already been executed.
             */
            void Await();

            /**
             * @brief Makes the calling thread wait for this task to finish.
             *
             * @param[in] duration The maximum amount of time to wait in milliseconds.
             *
             * @return @c true if the task has been executed, @c false if the duration elapsed first.
             */
            bool Await(AmUInt64 duration);

        private:
            std::condition_variable _condition;
            std::mutex _mutex;
            bool _done; // whether the task has been executed, guarded by the mutex
        };

        /**
         * @brief Pool tasks scheduler class.
         *
         * The Pool tasks scheduler can pick and run pool tasks on several multiple
         * threads. The number of threads is defined at initialization.
         *
         * The maximum number of tasks the pool can manage is defined by the @c AM_MAX_THREAD_POOL_TASKS
         * macro. The default value is @c 1024
         *
         * @ingroup core
         */
        class AM_API_PUBLIC Pool
        {
        public:
            /**
             * @brief Creates a new pool tasks scheduler instance.
             */
            Pool();

            /**
             * @brief Destructor.
             *
             * It waits for the threads to finish. Work may be unfinished.
             */
            ~Pool();

            /**
             * @brief Initializes and run the thread pool.
             *
             * @param[in] threadCount The number of threads in the pool. For thread count 0, work is done
             * at @ref AddTask call in the calling thread.
             */
            void Init(AmUInt32 threadCount);

            /**
             * @brief Add a task to the task list.
             *
             * @param[in] task The @c PoolTask to add. The task is not automatically deleted when the work is done.
             */
            void AddTask(std::shared_ptr<PoolTask> task);

            /**
             * @brief Called from worker thread to get a new task.
             *
             * @warning This method is called internally and should not be called in user code.
             *
             * @return The next @c PoolTask to execute, or @c nullptr if no task is available.
             */
            std::shared_ptr<PoolTask> GetWork();

            /**
             * @brief Gets the number of threads this pool is using.
             *
             * @return The total number of threads in the pool.
             */
            [[nodiscard]] AmUInt32 GetThreadCount() const;

            /**
             * @brief Indicates that the pool is running.
             *
             * @return @c true if the pool is running, @c false otherwise.
             */
            [[nodiscard]] bool IsRunning() const;

            /**
             * @brief Indicates that the pool has tasks pending.
             *
             * @return @c true if there are tasks pending, @c false otherwise.
             */
            [[nodiscard]] bool HasTasks() const;

            /**
             * @brief Gets the number of tasks in the pool.
             *
             * @return The number of tasks in the pool.
             */
            [[nodiscard]] AmInt32 GetTaskCount() const;

        private:
            AmUInt32 _threadCount; // number of threads
            AmThreadHandle* _thread; // array of thread handles
            std::mutex _workMutex; // mutex to protect task array/max task
            std::shared_ptr<PoolTask> _taskArray[AM_MAX_THREAD_POOL_TASKS]{}; // pointers to tasks
            std::atomic<AmInt32> _taskCount; // number of pending tasks
            AmInt32 _robin; // cyclic counter, used to pick jobs for threads
            std::atomic<bool> _running; // running flag, used to flag threads to Stop
        };
    } // namespace Thread
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_CORE_THREAD_H

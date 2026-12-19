#include "TestCommon.h"
#include "Thread.h"
#include "ThreadManager.h"
#include <algorithm>

namespace {
	// stop a worker and wait until it has left DoWork, so the Thread can be destroyed safely
	void Stop(const std::shared_ptr<Thread>& t) {
		t->Shutdown();
		::WaitForSingleObject(*t, 10000);
	}

	struct ScopedThread {
		std::shared_ptr<Thread> t = Thread::Create();
		~ScopedThread() {
			Stop(t);
		}
		Thread* operator->() const {
			return t.get();
		}
	};
}

TEST_CASE("A new worker thread starts suspended at Low activity", "[thread]") {
	ScopedThread t;
	REQUIRE(t->IsUserCreated());
	REQUIRE(t->IsSuspended());
	REQUIRE(t->GetActivityLevel() == ActivityLevel::Low);
	REQUIRE(t->GetWorkloadType() == WorkloadType::Spin);
	REQUIRE(t->GetId() != 0);
}

TEST_CASE("Activity level and suspend state can be changed", "[thread]") {
	ScopedThread t;
	for (auto level : { ActivityLevel::None, ActivityLevel::Medium, ActivityLevel::Busy, ActivityLevel::Maximum }) {
		t->SetActivityLevel(level);
		REQUIRE(t->GetActivityLevel() == level);
	}
	t->Resume();
	REQUIRE_FALSE(t->IsSuspended());
	t->Suspend();
	REQUIRE(t->IsSuspended());
}

TEST_CASE("Workload types", "[thread]") {
	ScopedThread t;
	for (auto type : { WorkloadType::Spin, WorkloadType::Integer, WorkloadType::Float, WorkloadType::Memory })
		REQUIRE(Thread::IsWorkloadSupported(type));

	for (auto type : { WorkloadType::Integer, WorkloadType::Float, WorkloadType::AVX2, WorkloadType::Memory, WorkloadType::Spin }) {
		if (Thread::IsWorkloadSupported(type)) {
			REQUIRE(t->SetWorkloadType(type));
			REQUIRE(t->GetWorkloadType() == type);
		}
	}

	SECTION("an unsupported workload is rejected and leaves the type alone") {
		if (!Thread::IsWorkloadSupported(WorkloadType::AVX2)) {
			REQUIRE(t->SetWorkloadType(WorkloadType::Float));
			REQUIRE_FALSE(t->SetWorkloadType(WorkloadType::AVX2));
			REQUIRE(t->GetWorkloadType() == WorkloadType::Float);
		}
	}
}

TEST_CASE("Every supported workload runs while the thread is active", "[thread]") {
	for (auto type : { WorkloadType::Spin, WorkloadType::Integer, WorkloadType::Float, WorkloadType::AVX2, WorkloadType::Memory }) {
		if (!Thread::IsWorkloadSupported(type))
			continue;
		DYNAMIC_SECTION("workload " << (int)type) {
			ScopedThread t;
			t->SetWorkloadType(type);
			t->SetActivityLevel(ActivityLevel::Maximum);
			t->Resume();
			::Sleep(300);
			// still alive, and it has consumed CPU time
			REQUIRE(::WaitForSingleObject(*t.t, 0) == WAIT_TIMEOUT);
			REQUIRE(t->GetCPUTime().GetTimeSpan() > 0);
		}
	}
}

TEST_CASE("Thread names", "[thread]") {
	ScopedThread t;
	REQUIRE(t->GetName().IsEmpty());
	REQUIRE(t->SetName(L"Test worker"));
	REQUIRE(t->GetName() == L"Test worker");
	REQUIRE(t->SetName(L""));
	REQUIRE(t->GetName().IsEmpty());
}

TEST_CASE("Affinity", "[thread]") {
	ScopedThread t;
	DWORD_PTR process, system;
	REQUIRE(::GetProcessAffinityMask(::GetCurrentProcess(), &process, &system));
	REQUIRE(process != 0);

	DWORD_PTR single = process & (~process + 1);		// lowest CPU of the process
	t->SetAffinity(single);
	REQUIRE(t->GetAffinity() == single);
	t->SetAffinity(process);
	REQUIRE(t->GetAffinity() == process);
}

TEST_CASE("Priority", "[thread]") {
	ScopedThread t;
	REQUIRE(::SetThreadPriority(*t.t, THREAD_PRIORITY_BELOW_NORMAL));
	REQUIRE(t->GetBasePriority() == THREAD_PRIORITY_BELOW_NORMAL);		// the priority level (despite the name)
	REQUIRE(::SetThreadPriority(*t.t, THREAD_PRIORITY_NORMAL));
	REQUIRE(t->GetBasePriority() == THREAD_PRIORITY_NORMAL);
	REQUIRE(t->GetPriority() > 0);		// the current (dynamic) priority, from the kernel
}

TEST_CASE("Stack limits and TEB are reported", "[thread]") {
	ScopedThread t;
	void* start = nullptr;
	void* end = nullptr;
	t->GetStackLimits(start, end);
	REQUIRE(start != nullptr);
	REQUIRE(end != nullptr);
	REQUIRE(start > end);		// the stack grows down
	REQUIRE(t->GetTeb() != nullptr);
}

TEST_CASE("CPU set can be read back", "[thread]") {
	ScopedThread t;
	std::vector<ULONG> set;
	REQUIRE(t->GetCpuSet(set));
	REQUIRE(set.empty());		// no selected CPU sets by default
}

TEST_CASE("History starts empty and never exceeds its size", "[thread]") {
	ScopedThread t;
	uint8_t samples[Thread::HistorySize];
	REQUIRE(t->GetHistory(samples) == 0);

	t->SetActivityLevel(ActivityLevel::Maximum);
	t->Resume();
	::Sleep(1200);		// samples are taken about every 400 ms
	int n = t->GetHistory(samples);
	REQUIRE(n >= 1);
	REQUIRE(n <= Thread::HistorySize);
	for (int i = 0; i < n; i++)
		REQUIRE(samples[i] <= 100);
}

TEST_CASE("A thread at Maximum reports CPU consumption", "[thread]") {
	ScopedThread t;
	t->SetActivityLevel(ActivityLevel::Maximum);
	t->Resume();
	::Sleep(1500);
	// 1/100 percent of the whole machine
	REQUIRE(t->GetCPU() > 0);
	REQUIRE(t->GetCPU() <= 10000);
}

TEST_CASE("CPU count", "[thread]") {
	REQUIRE(Thread::GetCPUCount() >= 1);
}

TEST_CASE("ThreadManager adds and removes user threads", "[threadmanager]") {
	ThreadManager mgr;
	REQUIRE(mgr.GetThreadCount() == 0);

	auto a = mgr.AddNewThread();
	auto b = mgr.AddNewThread();
	REQUIRE(mgr.GetThreadCount() == 2);
	REQUIRE(a->GetId() != b->GetId());

	REQUIRE_FALSE(mgr.RemoveThread(0));		// no such thread
	REQUIRE(mgr.RemoveThread(a->GetId()));
	REQUIRE(mgr.GetThreadCount() == 1);
	REQUIRE_FALSE(mgr.RemoveThread(a->GetId()));	// already gone

	::WaitForSingleObject(*a, 10000);
	REQUIRE(mgr.RemoveThread(b->GetId()));
	::WaitForSingleObject(*b, 10000);
	REQUIRE(mgr.GetThreadCount() == 0);
}

TEST_CASE("EnumThreads lists the process threads and keeps user threads", "[threadmanager]") {
	ThreadManager mgr;
	auto user = mgr.AddNewThread();

	mgr.EnumThreads();
	auto& all = mgr.GetThreads();
	REQUIRE(all.size() >= 2);		// at least the main thread and the new one

	// the user thread appears once, flagged as user created
	auto count = std::count_if(all.begin(), all.end(), [&](auto& t) { return t->GetId() == user->GetId(); });
	REQUIRE(count == 1);
	REQUIRE(mgr.GetUserThreads().size() == 1);
	REQUIRE(mgr.GetUserThreads()[0]->GetId() == user->GetId());

	// the current thread is among the enumerated ones
	REQUIRE(std::any_of(all.begin(), all.end(), [](auto& t) { return t->GetId() == ::GetCurrentThreadId(); }));

	// enumerating again does not duplicate anything
	auto before = all.size();
	mgr.EnumThreads();
	REQUIRE(mgr.GetThreads().size() == before);

	mgr.RemoveThread(user->GetId());
	::WaitForSingleObject(*user, 10000);
}

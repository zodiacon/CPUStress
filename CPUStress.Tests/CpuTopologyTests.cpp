#include "TestCommon.h"
#include "CpuTopology.h"
#include "Thread.h"
#include <set>

// the machine running the tests decides the topology, so these check invariants rather than fixed values

TEST_CASE("Topology matches the active processor count", "[topology]") {
	auto& topology = CpuTopology::Get();
	REQUIRE(topology.Cpus().size() == (size_t)Thread::GetCPUCount());
	REQUIRE(topology.GroupCount() >= 1);
}

TEST_CASE("CPU indices are group * 64 + number, sorted and unique", "[topology]") {
	auto& cpus = CpuTopology::Get().Cpus();
	std::set<int> indices;
	std::set<ULONG> setIds;
	int previous = -1;
	for (auto& cpu : cpus) {
		REQUIRE(cpu.Index == cpu.Group * 64 + cpu.Number);
		REQUIRE(cpu.Index > previous);
		previous = cpu.Index;
		indices.insert(cpu.Index);
		setIds.insert(cpu.CpuSetId);
	}
	REQUIRE(indices.size() == cpus.size());
	REQUIRE(setIds.size() == cpus.size());
}

TEST_CASE("Find returns the matching CPU or null", "[topology]") {
	auto& topology = CpuTopology::Get();
	for (auto& cpu : topology.Cpus()) {
		auto found = topology.Find(cpu.Index);
		REQUIRE(found != nullptr);
		REQUIRE(found->CpuSetId == cpu.CpuSetId);
	}
	REQUIRE(topology.Find(-1) == nullptr);
	REQUIRE(topology.Find(64 * 1000) == nullptr);
}

TEST_CASE("Core types are consistent with IsHybrid", "[topology]") {
	auto& topology = CpuTopology::Get();
	int p = topology.CountOf(CoreType::Performance), e = topology.CountOf(CoreType::Efficiency);
	int unknown = topology.CountOf(CoreType::Unknown);
	REQUIRE(p + e + unknown == (int)topology.Cpus().size());

	if (topology.IsHybrid()) {
		REQUIRE(p > 0);
		REQUIRE(e > 0);
		REQUIRE(unknown == 0);
	}
	else {
		REQUIRE(p == 0);
		REQUIRE(e == 0);
	}
	REQUIRE(topology.CpuSetIdsOf(CoreType::Performance).size() == (size_t)p);
	REQUIRE(topology.CpuSetIdsOf(CoreType::Efficiency).size() == (size_t)e);
}

TEST_CASE("Core type names", "[topology]") {
	REQUIRE(std::wstring(CpuTopology::TypeName(CoreType::Performance)) == L"P-core");
	REQUIRE(std::wstring(CpuTopology::TypeName(CoreType::Efficiency)) == L"E-core");
	REQUIRE(std::wstring(CpuTopology::TypeName(CoreType::Unknown)).empty());
	REQUIRE(std::wstring(CpuTopology::TypeShortName(CoreType::Performance)) == L"P");
	REQUIRE(std::wstring(CpuTopology::TypeShortName(CoreType::Efficiency)) == L"E");
	REQUIRE(std::wstring(CpuTopology::TypeShortName(CoreType::Unknown)).empty());
}

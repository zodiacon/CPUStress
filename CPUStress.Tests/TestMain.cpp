#include "TestCommon.h"
#include <catch2/catch_session.hpp>

// pch.h declares this for the production code
CAppModule _Module;

int main(int argc, char* argv[]) {
	return Catch::Session().run(argc, argv);
}

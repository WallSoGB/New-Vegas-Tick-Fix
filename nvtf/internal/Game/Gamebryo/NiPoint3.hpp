#pragma once

#include "Bethesda/BSMemObject.hpp"

class SPEC_EMPTY_BASES NiPoint3 : public BSMemObject {
public:
	float x;
	float y;
	float z;
};

ASSERT_SIZE(NiPoint3, 0xC);
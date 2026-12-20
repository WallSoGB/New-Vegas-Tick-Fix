#pragma once

#include "NiPoint3.hpp"

class SPEC_EMPTY_BASES NiMatrix3 : public BSMemObject {
public:
	float		m_pEntry[3][3];
};

ASSERT_SIZE(NiMatrix3, 0x24);
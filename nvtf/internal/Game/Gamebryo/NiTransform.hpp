#pragma once

#include "NiMatrix3.hpp"
#include "NiPoint3.hpp"

class NiTransform {
public:
	NiMatrix3	m_kRotate;
	NiPoint3	m_kTranslate;
	float		m_fScale;
};

ASSERT_SIZE(NiTransform, 0x34);
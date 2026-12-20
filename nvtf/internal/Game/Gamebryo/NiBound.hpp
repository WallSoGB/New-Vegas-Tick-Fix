#pragma once

#include "NiTransform.hpp"
#include "Bethesda/BSMemObject.hpp"

class SPEC_EMPTY_BASES NiBound : public BSMemObject {
public:
	constexpr NiBound() noexcept;
	constexpr NiBound(const NiPoint3& arCenter, float afRadius) noexcept;

	NiPoint3	m_kCenter;
	union {
		int32_t		m_iRadius;
		float		m_fRadius;
	};
};

ASSERT_SIZE(NiBound, 0x10);
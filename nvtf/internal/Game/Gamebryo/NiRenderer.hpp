#pragma once

#include "NiObject.hpp"
#include "NiCriticalSection.hpp"

class NiShader;
class NiDynamicEffectState;
class NiRenderedCubeMap;
class NiAccumulator;
class NiDX9Renderer;
class NiPropertyState;
class NiRenderTargetGroup;
class NiFrustum;

class NiRenderer : public NiObject {
public:
	NiRenderer();
	virtual ~NiRenderer();

	virtual void	DoMinimalFlip();

	struct _FrameState {
		enum State {
			OUTSIDE_FRAME			= 0,
			INSIDE_FRAME			= 1,
			INSIDE_OFFSCREEN_FRAME	= 2,
			WAITING_FOR_DISPLAY		= 3,
			INTERNAL_FRAME			= 4,
		};
	};
	using FrameState = _FrameState::State;

	NiPointer<NiAccumulator>		m_spAccum;
	NiPropertyState*				m_pkCurrProp;
	NiDynamicEffectState*			m_pkCurrEffects;
	NiPointer<NiShader>				m_spErrorShader;
	NiCriticalSection				m_kRendererLock;
	NiCriticalSection				m_kPrecacheCriticalSection;
	NiCriticalSection				m_kSourceDataCriticalSection;
	FrameState						m_eFrameState;
	uint32_t						m_uiFrameID;
	bool							m_bRenderTargetGroupActive;
	bool							m_bBatchRendering;

	void LockRenderer();
	bool TryLockRenderer();
	void UnlockRenderer();
};

ASSERT_SIZE(NiRenderer, 0x280)
ASSERT_OFFSET(NiRenderer, m_kRendererLock, 0x80)
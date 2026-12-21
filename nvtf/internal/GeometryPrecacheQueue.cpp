#include "GeometryPrecacheQueue.hpp"
#include "Bethesda/TESMain.hpp"
#include "Bethesda/NiObjectGarbage.hpp"
#include "Gamebryo/NiDX9Renderer.hpp"
#include "Gamebryo/NiD3DShaderInterface.hpp"

#include <ranges>

#include "shared/SafeWrite/SafeWrite.hpp"

#pragma comment(lib, "Synchronization.lib")

#define DEBUG_PRINTS 0

#if DEBUG_PRINTS
#include "shared/Utils/DebugLog.hpp"
#define DEBUG_MSG(...) _MESSAGE(__VA_ARGS__)
#else
#define DEBUG_MSG(...) __noop(__VA_ARGS__)
#endif

SRWLOCK												GeometryPrecacheQueue::kQueueLock = SRWLOCK_INIT;
std::vector<GeometryPrecacheQueue::QueuedObject>    GeometryPrecacheQueue::kQueue;
HANDLE 												GeometryPrecacheQueue::hPrecacheThread = nullptr;
DWORD 												GeometryPrecacheQueue::dwPrecacheThreadID = 0;
uint8_t												GeometryPrecacheQueue::ucProcessingFlags = 0;
bool												GeometryPrecacheQueue::bPauseProcessing = false;

bool												GeometryPrecacheQueue::bRespectMainThread = false;
bool												GeometryPrecacheQueue::bDelayedPrecache = false;

static void __fastcall AddObjectToGarbage(NiObject* apObject) {
	if (apObject && apObject->GetRefCount() <= 1)
		NiObjectGarbage::Add(apObject);
}

// Technically impossible, since we hold the ref count now
// (Leftover from when I didn't use a NiPointer for geom data, just like the game does), keeping as a debug sanity check
#ifndef NDEBUG
static HookUtils::VirtFuncDetour kPurgeGeometryDataDetour;
void GeometryPrecacheQueue::PurgeGeometryData(NiGeometryData* apGeomData) {
	AcquireSRWLockExclusive(&kQueueLock);
	const uint32_t uiQueueSize = kQueue.size();
	for (uint32_t i = 0; i < uiQueueSize; ++i) {
		QueuedObject& rObject = kQueue[i];
		if (rObject.spGeometryData == apGeomData) [[unlikely]] {
			assert(false);
			DEBUG_MSG("[ %08X ] Purging geometry data %p for \"%s\" from queue", GetCurrentThreadId(), apGeomData, rObject.spGeometry->GetName().c_str());
			AddObjectToGarbage(rObject.spGeometry);
			rObject.spGeometry = nullptr;
			rObject.spGeometryData = nullptr;
			rObject = std::move(kQueue.back());
			kQueue.pop_back();
			break;
		}
	}
	ReleaseSRWLockExclusive(&kQueueLock);
	ThisCall(kPurgeGeometryDataDetour, this, apGeomData);
}
#endif

static HookUtils::VirtFuncDetour kPrecacheGeometryDetour;
bool GeometryPrecacheQueue::PrecacheGeometry_ST(NiGeometry* apGeometry, uint32_t auiBonesPerPartition, uint32_t auiBonesPerVertex, NiD3DShaderDeclaration* apShaderDeclaration) {
	return ThisCall<bool>(kPrecacheGeometryDetour, this, apGeometry, auiBonesPerPartition, auiBonesPerVertex, apShaderDeclaration);
}

bool GeometryPrecacheQueue::PrecacheGeometry_MT(NiGeometry* apGeometry, uint32_t auiBonesPerPartition, uint32_t auiBonesPerVertex, NiD3DShaderDeclaration* apShaderDeclaration) {
	if (!apGeometry || !apGeometry->IsTriBasedGeometry()) [[unlikely]]
		return false;

	if (!apGeometry->GetShader()) [[unlikely]] {
		assert(false);
		return false;
	}

	constexpr uint32_t IMMEDIATE_FLAG_BIT = 31;

	bool bForceImmediate = _bittestandreset(&reinterpret_cast<LONG&>(auiBonesPerPartition), IMMEDIATE_FLAG_BIT);
	if (bRespectMainThread && !bForceImmediate)
		bForceImmediate = TESMain::GetSingleton()->uiMainThreadID == GetCurrentThreadId();

	if (bForceImmediate) [[unlikely]] {
		DEBUG_MSG("[ %08X ] Forcibly pre-caching geometry \"%s\" with data %p on current thread", GetCurrentThreadId(), apGeometry->GetName().c_str(), apGeometry->GetModelData());
		return PrecacheGeometry_ST(apGeometry, auiBonesPerPartition, auiBonesPerVertex, apShaderDeclaration);
	}

	if (!apShaderDeclaration)
		apShaderDeclaration = static_cast<NiD3DShaderInterface*>(apGeometry->GetShader())->GetShaderDecl();

	AcquireSRWLockExclusive(&kQueueLock);
	auto it = std::ranges::find_if(kQueue, [&](QueuedObject& arObject) -> bool {
		const bool bSameGeometry = arObject.spGeometry == apGeometry;
		if (bSameGeometry) {
			DEBUG_MSG("[ %08X ] Geometry \"%s\" with data %p is already queued!", GetCurrentThreadId(), apGeometry->GetName().c_str(), apGeometry->GetModelData());
			if (arObject.spGeometryData != apGeometry->GetModelData()) {
				assert(false);
				AddObjectToGarbage(arObject.spGeometryData);
				arObject.spGeometryData = apGeometry->GetModelData();
			}
			if (arObject.pShaderDeclaration != apShaderDeclaration) {
				assert(false);
				arObject.pShaderDeclaration = apShaderDeclaration;
			}
			if (IsHardwareSkinned(apGeometry, nullptr)) {
				if (arObject.usBonesPerPartition != auiBonesPerPartition) {
					assert(auiBonesPerPartition > 0);
					arObject.usBonesPerPartition = auiBonesPerPartition;
				}
				if (arObject.usBonesPerVertex != auiBonesPerVertex) {
					assert(auiBonesPerVertex > 0);
					arObject.usBonesPerVertex = auiBonesPerVertex;
				}
			}
		}
		return bSameGeometry;
	});
	if (it == kQueue.end()) {
		DEBUG_MSG("[ %08X ] Queuing geometry \"%s\" with data %p for precaching", GetCurrentThreadId(), apGeometry->GetName().c_str(), apGeometry->GetModelData());
		kQueue.emplace_back(apGeometry, apGeometry->GetModelData(), auiBonesPerPartition, auiBonesPerVertex, apShaderDeclaration);
	}
	ReleaseSRWLockExclusive(&kQueueLock);
	
	if (!bDelayedPrecache)
		RequestProcessing(ProcessingFlags::ADD_PRECACHE);

	return true;
}

SPEC_NAKED void __fastcall PerformPrecache_ST(NiDX9Renderer* apThis) {
	__asm {
		sub		esp, 0x24
		push	ebx
		push	ebp
		mov		eax, 0xE74125
		jmp		eax
	}
}

void GeometryPrecacheQueue::PerformPrecache_MT() {
	AcquireSRWLockShared(&kQueueLock);
	const bool bEmptyQueue = kQueue.empty();
	ReleaseSRWLockShared(&kQueueLock);
	const bool bEmptyPrepack = !GetPrepackObjectCount();

	if (bEmptyQueue && bEmptyPrepack)
		return;
	
	if (bRespectMainThread && GetCurrentThreadId() == TESMain::GetSingleton()->uiMainThreadID) {
		LockRenderer();
		PerformPrecache_ST(this);
		UnlockRenderer();
		return;
	}

	uint8_t ucFlags = ProcessingFlags::PRECACHE;
	if (!bEmptyQueue)
		ucFlags |= ProcessingFlags::ADD_PRECACHE;

	RequestProcessing(ucFlags);
}

void __fastcall GeometryPrecacheQueue::RequestProcessing(uint8_t aucFlags) {
	InterlockedOr8(reinterpret_cast<char*>(&ucProcessingFlags), aucFlags);
	WakeByAddressSingle(&ucProcessingFlags);
}

void __fastcall GeometryPrecacheQueue::PauseProcessing(bool abPause) {
	bPauseProcessing = abPause;
	WakeByAddressSingle(&bPauseProcessing);
}

// Runs after the frame has been rendered - this is where we can do our precaching
static HookUtils::CallDetour kUnlockRendererDetour;
void GeometryPrecacheQueue::StartProcessingHook() {
	ThisCall(kUnlockRendererDetour, this);
	PauseProcessing(false);
}

// Runs before the frame is rendered - we cannot do precaching while the frame is being rendered
static HookUtils::CallDetour kLockRendererDetour;
void GeometryPrecacheQueue::StopProcessingHook() {
	PauseProcessing(true);
	ThisCall(kLockRendererDetour, this);
}

uint32_t GeometryPrecacheQueue::GetPrepackObjectCount() {
	return InterlockedCompareExchange(&uiPrePackObjectCount, 0, 0);
}

void __fastcall GeometryPrecacheQueue::ProcessQueue(uint8_t aucFlags) {
	GeometryPrecacheQueue* pRenderer = static_cast<GeometryPrecacheQueue*>(NiDX9Renderer::GetSingleton());
	if (aucFlags & ProcessingFlags::ADD_PRECACHE) {
		AcquireSRWLockExclusive(&kQueueLock);
		const uint32_t uiQueueSize = kQueue.size();
		BSScrapBuffer<QueuedObject> kActiveObjects(kQueue.data(), uiQueueSize);
		kQueue.clear();
		ReleaseSRWLockExclusive(&kQueueLock);
		if (uiQueueSize)
			DEBUG_MSG("\n[ %08X ] Adding %i queued objects to precache", dwPrecacheThreadID, uiQueueSize);

		bool bPause = true;
		uint32_t uiIndex = 0;
		while (uiIndex < uiQueueSize && WaitOnAddress(&bPauseProcessing, &bPause, sizeof(bPause), INFINITE)) {
			const QueuedObject& rObject = kActiveObjects[uiIndex++];

			assert(rObject.spGeometry);
			assert(rObject.spGeometry->IsGeometry());
			assert(rObject.spGeometryData);

			DEBUG_MSG("[ %08X ] Pre-caching geometry \"%s\" with data %p", dwPrecacheThreadID, rObject.spGeometry->GetName().c_str(), rObject.spGeometryData.m_pObject);

			pRenderer->PrecacheGeometry_ST(rObject.spGeometry, rObject.usBonesPerPartition, rObject.usBonesPerVertex, rObject.pShaderDeclaration);
		}
	}

	if (aucFlags & ProcessingFlags::PRECACHE) {
		bool bPause = true;
		if (pRenderer->GetPrepackObjectCount() && WaitOnAddress(&bPauseProcessing, &bPause, sizeof(bPause), INFINITE)) {
			DEBUG_MSG("\n[ %08X ] Pre-caching %i objects in pre-pack list", dwPrecacheThreadID, pRenderer->uiPrePackObjectCount);
			PerformPrecache_ST(pRenderer);
		}
	}
}

DWORD __stdcall GeometryPrecacheQueue::ThreadProc(LPVOID lpThreadParameter) {
	while (true) {
		bool bPause = true;
		WaitOnAddress(&bPauseProcessing, &bPause, sizeof(bPause), INFINITE);

		uint8_t ucFlags = 0;
		WaitOnAddress(&ucProcessingFlags, &ucFlags, sizeof(ucFlags), INFINITE);
		
		ucFlags = InterlockedExchange8(reinterpret_cast<char*>(&ucProcessingFlags), 0);
		ProcessQueue(ucFlags);
	}

	return 0;
}

HookUtils::CallDetour kShaderInitDetour;
void GeometryPrecacheQueue::InitializeThread() {
	CdeclCall(kShaderInitDetour);
	kQueue.reserve(32);
	ucProcessingFlags = 0;
	bPauseProcessing = false;

	hPrecacheThread = CreateThread(nullptr, 0x10000, ThreadProc, nullptr, 0, &dwPrecacheThreadID);
	if (hPrecacheThread) [[likely]] {
		wchar_t cThreadName[32];
		_snwprintf_s(cThreadName, sizeof(cThreadName), L"[NVTF] Geometry Precache Queue");
		SetThreadDescription(hPrecacheThread, cThreadName);
	}
	else [[unlikely]] {
		assert(false);
	}
}

void GeometryPrecacheQueue::InitHooks() {
	kShaderInitDetour.ReplaceCall(0x86B066, InitializeThread);

	kPrecacheGeometryDetour.ReplaceVirtualFunc(0x10EE5A8, &PrecacheGeometry_MT);
	HookUtils::WriteRelJump(0xE74120, &PerformPrecache_MT);

#ifndef NDEBUG
	kPurgeGeometryDataDetour.ReplaceVirtualFunc(0x10EE5AC, &PurgeGeometryData);
#endif

	kLockRendererDetour.ReplaceCall(0x86FF94, &StopProcessingHook);
	kUnlockRendererDetour.ReplaceCall(0x870594, &StartProcessingHook);
}

GeometryPrecacheQueue::QueuedObject::QueuedObject(NiGeometry* apGeo, NiGeometryData* apGeomData, uint16_t ausBonesPerPartition, uint16_t ausBonesPerVertex, NiD3DShaderDeclaration* apShader) :
	spGeometry(apGeo),
	spGeometryData(apGeomData),
	usBonesPerPartition(ausBonesPerPartition),
	usBonesPerVertex(ausBonesPerVertex),
	pShaderDeclaration(apShader)
{
}

GeometryPrecacheQueue::QueuedObject::QueuedObject(const QueuedObject& arOther) :
	spGeometry(arOther.spGeometry),
	spGeometryData(arOther.spGeometryData),
	usBonesPerPartition(arOther.usBonesPerPartition),
	usBonesPerVertex(arOther.usBonesPerVertex),
	pShaderDeclaration(arOther.pShaderDeclaration)
{
}

GeometryPrecacheQueue::QueuedObject::QueuedObject(QueuedObject&& arOther) noexcept :
	spGeometry(std::move(arOther.spGeometry)),
	spGeometryData(std::move(arOther.spGeometryData)),
	usBonesPerPartition(arOther.usBonesPerPartition),
	usBonesPerVertex(arOther.usBonesPerVertex),
	pShaderDeclaration(arOther.pShaderDeclaration)
{
	arOther.usBonesPerPartition = 0;
	arOther.usBonesPerVertex = 0;
	arOther.pShaderDeclaration = nullptr;
}

GeometryPrecacheQueue::QueuedObject::~QueuedObject() {
	AddObjectToGarbage(spGeometry);
	AddObjectToGarbage(spGeometryData);
}

GeometryPrecacheQueue::QueuedObject& __fastcall GeometryPrecacheQueue::QueuedObject::operator=(const QueuedObject& arOther) {
	if (this != &arOther) {
		spGeometry = arOther.spGeometry;
		spGeometryData = arOther.spGeometryData;
		usBonesPerPartition = arOther.usBonesPerPartition;
		usBonesPerVertex = arOther.usBonesPerVertex;
		pShaderDeclaration = arOther.pShaderDeclaration;
	}
	return *this;
}

GeometryPrecacheQueue::QueuedObject& __fastcall GeometryPrecacheQueue::QueuedObject::operator=(QueuedObject&& arOther) noexcept {
	if (this != &arOther) {
		spGeometry = std::move(arOther.spGeometry);
		spGeometryData = std::move(arOther.spGeometryData);
		usBonesPerPartition = arOther.usBonesPerPartition;
		usBonesPerVertex = arOther.usBonesPerVertex;
		pShaderDeclaration = arOther.pShaderDeclaration;

		arOther.usBonesPerPartition = 0;
		arOther.usBonesPerVertex = 0;
		arOther.pShaderDeclaration = nullptr;
	}
	return *this;
}

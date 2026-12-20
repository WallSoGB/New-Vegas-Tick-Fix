#pragma once

#include "Gamebryo/NiGeometry.hpp"
#include "Gamebryo/NiDX9Renderer.hpp"
#include <vector>

#include <shared/BSMemory/BSMemoryUtils.hpp>
template<class T>
using BSScrapVector = std::vector<T, BSScrapAllocator<T>>;

class NiD3DShaderDeclaration;
class NiNode;

class GeometryPrecacheQueue : public NiDX9Renderer {
private:
	enum ProcessingFlags : uint8_t {
		NONE			= 0,
		ADD_PRECACHE	= 1 << 0,
		PRECACHE		= 1 << 1,
	};

	struct QueuedObject {
		QueuedObject() = default;
		QueuedObject(NiGeometry* apGeo, NiGeometryData* apGeomData, uint16_t ausBonesPerPartition, uint16_t ausBonesPerVertex, NiD3DShaderDeclaration* apShader);
		QueuedObject(const QueuedObject& arOther);
		QueuedObject(QueuedObject&& arOther) noexcept;
		~QueuedObject();

		NiPointer<NiGeometry>		spGeometry;
		NiPointer<NiGeometryData>	spGeometryData;
		uint16_t					usBonesPerPartition = 0;
		uint16_t					usBonesPerVertex	= 0;
		NiD3DShaderDeclaration*		pShaderDeclaration	= nullptr;

		QueuedObject& __fastcall operator=(const QueuedObject& arOther);
		QueuedObject& __fastcall operator=(QueuedObject&& arOther) noexcept;
	};

	static uint8_t ucProcessingFlags;
	static bool bPauseProcessing;

	static uint8_t ucProcessingStage;

	static SRWLOCK									kQueueLock;
	static std::vector<QueuedObject>				kQueue;
	static HANDLE 									hPrecacheThread;
	static DWORD 									dwPrecacheThreadID;

	void PurgeGeometryData(NiGeometryData* apGeomData);
	bool PrecacheGeometry_ST(NiGeometry* apGeometry, uint32_t auiBonesPerPartition, uint32_t auiBonesPerVertex, NiD3DShaderDeclaration* apShaderDeclaration);
	bool PrecacheGeometry_MT(NiGeometry* apGeometry, uint32_t auiBonesPerPartition, uint32_t auiBonesPerVertex, NiD3DShaderDeclaration* apShaderDeclaration);
	void PerformPrecache_MT();

	static void __fastcall RequestProcessing(uint8_t aucFlags);
	static void __fastcall PauseProcessing(bool abPause);

	void StartProcessingHook();
	void StopProcessingHook();

	uint32_t GetPrepackObjectCount();

	static void __fastcall ProcessQueue(uint8_t aucFlags);
	static DWORD __stdcall ThreadProc(LPVOID lpThreadParameter);
	static void InitializeThread();

public:
	static bool bRespectMainThread;
	static bool bDelayedPrecache;

	static void InitHooks();
};
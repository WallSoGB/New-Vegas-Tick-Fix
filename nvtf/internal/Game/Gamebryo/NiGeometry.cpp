#include "NiGeometry.hpp"

// GAME - 0x5495F0
NiGeometryData* NiGeometry::GetModelData() const {
	return m_spModelData;
}

// GAME - 0x43FAD0
NiSkinInstance* NiGeometry::GetSkinInstance() const {
	return m_spSkinInstance;
}

// GAME - 0x4ADDE0
void NiGeometry::SetSkinInstance(NiSkinInstance* apSkinInstance) {
	m_spSkinInstance = apSkinInstance;
}

// GAME - 0x4030B0
NiShader* NiGeometry::GetShader() const {
	return m_pShader;
}

// GAME - 0x874460
void NiGeometry::SetShader(NiShader* apShader) {
	m_pShader = apShader;
}
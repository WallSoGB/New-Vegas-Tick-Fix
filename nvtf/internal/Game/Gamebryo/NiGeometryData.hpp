#pragma once

#include "NiObject.hpp"
#include "NiBound.hpp"
#include "NiShaderDeclaration.hpp"
#include "NiAdditionalGeometryData.hpp"

NiSmartPointer(NiGeometryData);

class NiGeometryBufferData;
class NiColorA;
class NiPoint2;
class NiTriStripsData;
class NiTriShapeData;

class NiGeometryData : public NiObject {
public:
	NiGeometryData();
	virtual ~NiGeometryData();

	virtual void				SetActiveVertexCount(uint16_t ausActive);
	virtual uint16_t			GetActiveVertexCount() const;
	virtual NiTriStripsData*	IsStripsData() const;
	virtual NiTriShapeData*		IsShapeData() const;
	virtual bool				ContainsVertexData(NiShaderDeclaration::Parameter aeParameter) const;
	virtual void				CalculateNormals();

	enum Consistency {
		MUTABLE				= 0,
		STATIC				= 1u << 14,
		CONSISTENCY_MASK	= 0x7000,
	};

	enum KeepFlags {
		KEEP_NONE		= 0,
		KEEP_XYZ		= 1u <<  0,
		KEEP_NORM		= 1u <<  1,
		KEEP_COLOR		= 1u <<  2,
		KEEP_UV			= 1u <<  3,
		KEEP_INDICES	= 1u <<  4,
		KEEP_BONEDATA	= 1u <<  5,
		KEEP_ALL		= 0x3F,
	};

	enum DataFlags {
		NBT_METHOD_NONE			= 0,
		NBT_METHOD_NDL			= 1u << 12,
		NBT_METHOD_DEPRECATED	= 1u << 13,
		NBT_METHOD_ATI			= 1u << 14,
		NBT_METHOD_MASK			= 0xF000,
		TEXTURE_SET_MASK		= 0x3F
	};

	enum Compression {
		COMPRESS_NORM		= 1u << 0,
		COMPRESS_COLOR		= 1u << 1,
		COMPRESS_UV			= 1u << 2,
		COMPRESS_WEIGHT		= 1u << 3,
		COMPRESS_POSITION	= 1u << 4,
		COMPRESS_ALL		= 0x1F,
	};

	enum MarkAsChangedFlags {
		VERTEX_MASK				= 1u << 0,
		NORMAL_MASK				= 1u << 1,
		COLOR_MASK				= 1u << 2,
		TEXTURE_MASK			= 1u << 3,
		TRIANGLE_INDEX_MASK		= 1u << 4,
		TRIANGLE_COUNT_MASK		= 1u << 5,
		ALL_MASK				= VERTEX_MASK | NORMAL_MASK | COLOR_MASK | TEXTURE_MASK,
		DIRTY_MASK				= 0xFFF,
	};

	uint16_t							m_usVertices;
	uint16_t							m_usID;
	Bitfield16							m_usDataFlags;
	Bitfield16							m_usDirtyFlags;
	NiBound								m_kBound;
	NiPoint3*							m_pkVertex;
	NiPoint3*							m_pkNormal;
	NiColorA*							m_pkColor;
	NiPoint2*							m_pkTexture;
	NiPointer<NiAdditionalGeometryData> m_spAdditionalGeomData;
	NiGeometryBufferData*				m_pkBuffData;
	Bitfield8							m_ucKeepFlags;
	Bitfield8							m_ucCompressFlags;
	bool								m_bVBLocked;
	bool								m_bVBLockWrite;
	bool								m_bSaveVertexData;

	NIRTTI_ADDRESS(0x11F4884);
};

ASSERT_SIZE(NiGeometryData, 0x40);
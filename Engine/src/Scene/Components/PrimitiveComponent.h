#pragma once
#include "Utilities/GeometryGenerator.h"
#include "Reflection/ReflectionFwd.h"
#include "Asset/Material.h"
#include "Core/core.h"

#include <cstdint>

class Mesh;

struct PrimitiveComponent
{
	Ref<Mesh> mesh;
	Ref<Material> material;

	enum class Shape
	{
		Cube,
		Sphere,
		Plane,
		Cylinder,
		Cone,
		Torus,
		Capsule
	};

	Shape type = Shape::Cube;

	bool needsUpdating = true;

	float cubeWidth = 1.0f;
	float cubeHeight = 1.0f;
	float cubeDepth = 1.0f;

	float sphereRadius = 0.5f;
	uint32_t sphereLongitudeLines = 16;
	uint32_t sphereLatitudeLines = 32;

	float planeWidth = 1.0f;
	float planeLength = 1.0f;
	uint32_t planeWidthLines = 2;
	uint32_t planeLengthLines = 2;
	float planeTileU = 1.0f;
	float planeTileV = 1.0f;

	float cylinderBottomRadius = 0.5f;
	float cylinderTopRadius = 0.5f;
	float cylinderHeight = 1.0f;
	uint32_t cylinderSliceCount = 32;
	uint32_t cylinderStackCount = 5;

	float coneBottomRadius = 0.5f;
	float coneHeight = 1.0f;
	uint32_t coneSliceCount = 32;
	uint32_t coneStackCount = 5;

	float torusOuterRadius = 1.0f;
	float torusInnerRadius = 0.4f;
	uint32_t torusSliceCount = 32;

	float capsuleRadius = 0.5f;
	float capsuleHeight = 2.0f;
	uint32_t capsuleSliceCount = 32;
	uint32_t capsuleStackCount = 8;

	PrimitiveComponent() = default;
	PrimitiveComponent(Shape shape)
		:type(shape) {
		SetType(shape);
	}

	// Cube
	PrimitiveComponent(float cubeWidth, float cubeHeight, float cubeDepth)
	{
		SetCube(cubeWidth, cubeHeight, cubeDepth);
	}

	//Sphere
	PrimitiveComponent(float sphereRadius, uint32_t sphereLongitudeLines, uint32_t sphereLatitudeLines)
	{
		SetSphere(sphereRadius, sphereLongitudeLines, sphereLatitudeLines);
	}

	// Plane
	PrimitiveComponent(float planeWidth, float planeLength, uint32_t planeWidthLines, uint32_t planeLengthLines, float planeTileU, float planeTileV)
	{
		SetPlane(planeWidth, planeLength, planeWidthLines, planeLengthLines, planeTileU, planeTileV);
	}

	// Cylinder
	PrimitiveComponent(float cylinderBottomRadius, float cylinderTopRadius, float cylinderHeight, uint32_t cylinderSliceCount, uint32_t cylinderStackCount)
	{
		SetCylinder(cylinderBottomRadius, cylinderTopRadius, cylinderHeight, cylinderSliceCount, cylinderStackCount);
	}

	//Cone
	PrimitiveComponent(float coneBottomRadius, float coneHeight, uint32_t coneSliceCount, uint32_t coneStackCount)
	{
		SetCone(coneBottomRadius, coneHeight, coneSliceCount, coneStackCount);
	}

	//Torus
	PrimitiveComponent(float torusOuterRadius, float torusInnerRadius, uint32_t torusSliceCount)
	{
		SetTorus(torusOuterRadius, torusInnerRadius, torusSliceCount);
	}

	PrimitiveComponent(const PrimitiveComponent&) = default;
	PrimitiveComponent& operator=(const PrimitiveComponent&) = default;

	void SetCube(float width, float depth, float height)
	{
		cubeWidth = width;
		cubeDepth = depth;
		cubeHeight = height;
		type = Shape::Cube;
		needsUpdating = false;
		mesh = GeometryGenerator::CreateCube(cubeWidth, cubeHeight, cubeDepth);
		if (!material) material = Material::GetDefaultMaterial();
	}

	void SetSphere(float radius, uint32_t longitudeLines, uint32_t latitudeLines)
	{
		sphereRadius = radius;
		sphereLongitudeLines = longitudeLines;
		sphereLatitudeLines = latitudeLines;
		type = Shape::Sphere;
		needsUpdating = false;
		mesh = GeometryGenerator::CreateSphere(radius, longitudeLines, latitudeLines);
		if (!material) material = Material::GetDefaultMaterial();
	}

	void SetPlane(float width, float length, uint32_t widthLines, uint32_t lengthLines, float tileU, float tileV)
	{
		planeWidth = width;
		planeLength = length;
		planeWidthLines = widthLines;
		planeLengthLines = lengthLines;
		planeTileU = tileU;
		planeTileV = tileV;
		type = Shape::Plane;
		needsUpdating = false;
		mesh = GeometryGenerator::CreateGrid(width, length, widthLines, lengthLines, tileU, tileV);
		if (!material) material = Material::GetDefaultMaterial();
	}

	void SetCylinder(float bottomRadius, float topRadius, float height, uint32_t sliceCount, uint32_t stackCount)
	{
		cylinderBottomRadius = bottomRadius;
		cylinderTopRadius = topRadius;
		cylinderHeight = height;
		cylinderSliceCount = sliceCount;
		cylinderStackCount = stackCount;
		type = Shape::Cylinder;
		needsUpdating = false;
		mesh = GeometryGenerator::CreateCylinder(bottomRadius, topRadius, height, sliceCount, stackCount);
		if (!material) material = Material::GetDefaultMaterial();
	}

	void SetCone(float bottomRadius, float height, uint32_t sliceCount, uint32_t stackCount)
	{
		coneBottomRadius = bottomRadius;
		coneHeight = height;
		coneSliceCount = sliceCount;
		coneStackCount = stackCount;
		type = Shape::Cone;
		needsUpdating = false;
		mesh = GeometryGenerator::CreateCylinder(bottomRadius, 0, height, sliceCount, stackCount);
		if (!material) material = Material::GetDefaultMaterial();
	}

	void SetTorus(float outerRadius, float innerRadius, uint32_t sliceCount)
	{
		torusOuterRadius = outerRadius;
		torusInnerRadius = innerRadius;
		torusSliceCount = sliceCount;
		type = Shape::Torus;
		needsUpdating = false;
		mesh = GeometryGenerator::CreateTorus(outerRadius, innerRadius, sliceCount);
		if (!material) material = Material::GetDefaultMaterial();
	}

	void SetCapsule(float radius, float height, uint32_t sliceCount, uint32_t stackCount)
	{
		capsuleRadius = radius;
		capsuleHeight = height;
		capsuleSliceCount = sliceCount;
		capsuleStackCount = stackCount;
		type = Shape::Capsule;
		needsUpdating = false;
		mesh = GeometryGenerator::CreateCapsule(radius, height, sliceCount, stackCount);
		if (!material) material = Material::GetDefaultMaterial();
	}

	void SetType(Shape shape)
	{
		switch (shape)
		{
		case PrimitiveComponent::Shape::Cube:
			SetCube(cubeWidth, cubeDepth, cubeHeight);
			return;
		case PrimitiveComponent::Shape::Sphere:
			SetSphere(sphereRadius, sphereLongitudeLines, sphereLatitudeLines);
			return;
		case PrimitiveComponent::Shape::Plane:
			SetPlane(planeWidth, planeLength, planeWidthLines, planeLengthLines, planeTileU, planeTileV);
			return;
		case PrimitiveComponent::Shape::Cylinder:
			SetCylinder(cylinderBottomRadius, cylinderTopRadius, cylinderHeight, cylinderSliceCount, cylinderStackCount);
			return;
		case PrimitiveComponent::Shape::Cone:
			SetCone(coneBottomRadius, coneHeight, coneSliceCount, coneStackCount);
			return;
		case PrimitiveComponent::Shape::Torus:
			SetTorus(torusOuterRadius, torusInnerRadius, torusSliceCount);
			return;
		case PrimitiveComponent::Shape::Capsule:
			SetCapsule(capsuleRadius, capsuleHeight, capsuleSliceCount, capsuleStackCount);
			return;
		}
	}

	operator PrimitiveComponent::Shape& () { return type; }
	operator const PrimitiveComponent::Shape& () { return type; }
	static void Describe(Reflection::Builder<PrimitiveComponent>& c);
};
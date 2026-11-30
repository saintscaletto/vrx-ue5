// Copyright (c) 2026 VRX-UE5 contributors. Apache-2.0.

#include "Common/VRXMeshLibrary.h"

#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "VRXUE5.h"

bool UVRXMeshLibrary::EnableComplexCollision(UStaticMesh* Mesh)
{
	if (Mesh == nullptr)
	{
		return false;
	}

	if (Mesh->GetBodySetup() == nullptr)
	{
		Mesh->CreateBodySetup();
	}

	UBodySetup* BodySetup = Mesh->GetBodySetup();
	if (BodySetup == nullptr)
	{
		UE_LOG(LogVRX, Warning, TEXT("Could not create a body setup on %s"), *Mesh->GetName());
		return false;
	}

	// Complex-as-simple traces against the render triangles: exact, and no separate
	// convex decomposition has to be built for a 2.7 km terrain mesh.
	BodySetup->CollisionTraceFlag = ECollisionTraceFlag::CTF_UseComplexAsSimple;
	BodySetup->bDoubleSidedGeometry = true;

	Mesh->MarkPackageDirty();
	UE_LOG(LogVRX, Log, TEXT("Collision enabled (complex as simple) on %s"), *Mesh->GetName());
	return true;
}

bool UVRXMeshLibrary::HasCollision(UStaticMesh* Mesh)
{
	if (Mesh == nullptr)
	{
		return false;
	}

	const UBodySetup* BodySetup = Mesh->GetBodySetup();
	return BodySetup != nullptr && BodySetup->CollisionTraceFlag != ECollisionTraceFlag::CTF_UseDefault;
}

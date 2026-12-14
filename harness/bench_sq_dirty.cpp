// Dirty-list scaling probe for the default scene-query path (SqManager).
// Experimental harness.
#include "PxPhysicsAPI.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace physx;

static PxDefaultAllocator gAllocator;
static PxDefaultErrorCallback gError;

int main(int argc, char** argv)
{
	const PxU32 N = argc > 1 ? PxU32(atoi(argv[1])) : 20000;
	const char* mode = argc > 2 ? argv[2] : "mark";
	const bool mark = strcmp(mode, "nomark") != 0;
	const bool flush = strcmp(mode, "flush") == 0;

	if (strcmp(mode, "mark") && strcmp(mode, "flush") && strcmp(mode, "nomark"))
	{
		printf("mode must be mark, flush or nomark\n");
		return 1;
	}

	PxFoundation* foundation = PxCreateFoundation(PX_PHYSICS_VERSION, gAllocator, gError);
	PxPhysics* physics = PxCreatePhysics(PX_PHYSICS_VERSION, *foundation, PxTolerancesScale(), false, NULL);
	PxDefaultCpuDispatcher* dispatcher = PxDefaultCpuDispatcherCreate(1);
	PxSceneDesc sceneDesc(physics->getTolerancesScale());
	sceneDesc.gravity = PxVec3(0.0f, -9.81f, 0.0f);
	sceneDesc.cpuDispatcher = dispatcher;
	sceneDesc.filterShader = PxDefaultSimulationFilterShader;
	PxScene* scene = physics->createScene(sceneDesc);

	PxMaterial* material = physics->createMaterial(0.5f, 0.5f, 0.5f);
	PxShape* sharedShape = physics->createShape(PxBoxGeometry(0.1f, 0.1f, 0.1f), *material);

	std::vector<PxRigidDynamic*> actors;
	actors.reserve(N);
	for (PxU32 i = 0; i < N; ++i)
	{
		PxRigidDynamic* a = physics->createRigidDynamic(PxTransform(PxVec3(float(i % 100), float(i / 100), 0.0f)));
		a->attachShape(*sharedShape);
		scene->addActor(*a);
		actors.push_back(a);
	}

	if (mark)
	{
		for (PxU32 i = 0; i < N; ++i)
			actors[i]->setGlobalPose(PxTransform(PxVec3(float(i % 100) + 0.25f, float(i / 100), 0.0f)));
	}
	if (flush)
	{
		PxRaycastBuffer hit;
		scene->raycast(PxVec3(-1000.0f, -1000.0f, -1000.0f), PxVec3(1.0f, 0.0f, 0.0f), 0.01f, hit);
	}

	using clock = std::chrono::high_resolution_clock;
	const auto t0 = clock::now();
	for (PxU32 i = 0; i < N; ++i)
		scene->removeActor(*actors[i], false);
	const auto t1 = clock::now();
	const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
	printf("N=%u mode=%s removeAll=%.3f ms (%.3f us/shape)\n", N, mode, ms, 1000.0 * ms / double(N));

	scene->release();
	sharedShape->release();
	physics->release();
	dispatcher->release();
	foundation->release();
	return 0;
}

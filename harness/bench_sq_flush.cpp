// Flush-side cost probe for the scene-query dirty list.
// Experimental harness.
#include "PxPhysicsAPI.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace physx;

static PxDefaultAllocator gAllocator;
static PxDefaultErrorCallback gError;

using clock_t_ = std::chrono::high_resolution_clock;

int main(int argc, char** argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	const PxU32 N = argc > 1 ? PxU32(atoi(argv[1])) : 32000;
	const char* mode = argc > 2 ? argv[2] : "flush";
	const bool removeHalf = strcmp(mode, "remove") == 0 || strcmp(mode, "removenoflush") == 0;
	const bool flush = strcmp(mode, "removenoflush") != 0;

	if (strcmp(mode, "flush") && strcmp(mode, "remove") && strcmp(mode, "removenoflush"))
	{
		printf("mode must be flush, remove or removenoflush\n");
		return 1;
	}

	PxFoundation* foundation = PxCreateFoundation(PX_PHYSICS_VERSION, gAllocator, gError);
	PxPhysics* physics = PxCreatePhysics(PX_PHYSICS_VERSION, *foundation, PxTolerancesScale(), false, NULL);
	PxDefaultCpuDispatcher* dispatcher = PxDefaultCpuDispatcherCreate(1);
	PxSceneDesc sceneDesc(physics->getTolerancesScale());
	sceneDesc.cpuDispatcher = dispatcher;
	sceneDesc.filterShader = PxDefaultSimulationFilterShader;
	PxScene* scene = physics->createScene(sceneDesc);
	PxMaterial* material = physics->createMaterial(0.5f, 0.5f, 0.5f);
	PxShape* sharedShape = physics->createShape(PxBoxGeometry(0.25f, 0.25f, 0.25f), *material);

	std::vector<PxRigidStatic*> actors;
	actors.reserve(N);
	for (PxU32 i = 0; i < N; ++i)
	{
		PxRigidStatic* a = physics->createRigidStatic(PxTransform(PxVec3(float(i % 200) * 2.0f, float(i / 200) * 2.0f, 0.0f)));
		a->attachShape(*sharedShape);
		scene->addActor(*a);
		actors.push_back(a);
	}

	for (PxU32 i = 0; i < N; ++i)
		actors[i]->setGlobalPose(PxTransform(PxVec3(float(i % 200) * 2.0f + 0.5f, float(i / 200) * 2.0f, 0.0f)));

	double removeMs = 0.0;
	if (removeHalf)
	{
		const auto t0 = clock_t_::now();
		for (PxU32 i = 0; i < N; i += 2)
			scene->removeActor(*actors[i], false);
		removeMs = std::chrono::duration<double, std::milli>(clock_t_::now() - t0).count();
	}

	double flushMs = 0.0;
	if (flush)
	{
		PxRaycastBuffer hit;
		const auto t0 = clock_t_::now();
		scene->raycast(PxVec3(-1000.0f, -1000.0f, -1000.0f), PxVec3(1.0f, 0.0f, 0.0f), 0.01f, hit);
		flushMs = std::chrono::duration<double, std::milli>(clock_t_::now() - t0).count();
	}

	printf("N=%u mode=%s remove=%.3f ms flush=%.3f ms\n", N, mode, removeMs, flushMs);

	for (PxU32 i = 0; i < N; ++i)
	{
		if (removeHalf && (i % 2) == 0)
		{
			actors[i]->release();
			continue;
		}
		scene->removeActor(*actors[i], false);
		actors[i]->release();
	}
	scene->release();
	sharedShape->release();
	physics->release();
	dispatcher->release();
	foundation->release();
	return 0;
}

// Correctness harness for the scene-query dirty list under move/remove/reuse.
// Experimental harness; run against baseline and patched builds.
#include "PxPhysicsAPI.h"

#include <cstdio>
#include <vector>

using namespace physx;

static PxDefaultAllocator gAllocator;
static PxDefaultErrorCallback gError;
static int gFailures = 0;

static void check(bool ok, const char* what)
{
	if (!ok)
	{
		printf("FAIL: %s\n", what);
		++gFailures;
	}
	else
	{
		printf("ok:   %s\n", what);
	}
}

static bool hitAt(PxScene* scene, float x, float y)
{
	PxRaycastBuffer buf;
	const PxVec3 origin(x, y, 10.0f);
	const PxVec3 dir(0.0f, 0.0f, -1.0f);
	const bool hit = scene->raycast(origin, dir, 1000.0f, buf);
	return hit && buf.hasBlock;
}

int main()
{
	setvbuf(stdout, NULL, _IONBF, 0);
	PxFoundation* foundation = PxCreateFoundation(PX_PHYSICS_VERSION, gAllocator, gError);
	PxPhysics* physics = PxCreatePhysics(PX_PHYSICS_VERSION, *foundation, PxTolerancesScale(), false, NULL);
	PxDefaultCpuDispatcher* dispatcher = PxDefaultCpuDispatcherCreate(1);
	PxSceneDesc sceneDesc(physics->getTolerancesScale());
	sceneDesc.cpuDispatcher = dispatcher;
	sceneDesc.filterShader = PxDefaultSimulationFilterShader;
	PxScene* scene = physics->createScene(sceneDesc);
	PxMaterial* material = physics->createMaterial(0.5f, 0.5f, 0.5f);
	PxShape* sharedShape = physics->createShape(PxBoxGeometry(0.25f, 0.25f, 0.25f), *material);

	// 1. Move a static shape, then query without removing it.
	{
		PxRigidStatic* a = physics->createRigidStatic(PxTransform(PxVec3(0.0f, 0.0f, 0.0f)));
		a->attachShape(*sharedShape);
		scene->addActor(*a);
		a->setGlobalPose(PxTransform(PxVec3(10.0f, 0.0f, 0.0f)));
		check(hitAt(scene, 10.0f, 0.0f), "moved static shape is at the new pose");
		check(!hitAt(scene, 0.0f, 0.0f), "moved static shape left the old pose");
		scene->removeActor(*a, false);
		a->release();
	}

	// 2. Move a shape and remove it before the query flush.
	{
		PxRigidStatic* a = physics->createRigidStatic(PxTransform(PxVec3(20.0f, 0.0f, 0.0f)));
		a->attachShape(*sharedShape);
		scene->addActor(*a);
		a->setGlobalPose(PxTransform(PxVec3(21.0f, 0.0f, 0.0f)));
		scene->removeActor(*a, false);
		a->release();
		check(!hitAt(scene, 21.0f, 0.0f), "moved-then-removed shape is gone (new pose)");
		check(!hitAt(scene, 20.0f, 0.0f), "moved-then-removed shape is gone (old pose)");
	}

	// 3. Remove a dirty shape, then add a new shape that reuses its pruner handle.
	{
		PxRigidStatic* a = physics->createRigidStatic(PxTransform(PxVec3(30.0f, 0.0f, 0.0f)));
		a->attachShape(*sharedShape);
		scene->addActor(*a);
		a->setGlobalPose(PxTransform(PxVec3(31.0f, 0.0f, 0.0f)));
		scene->removeActor(*a, false);
		a->release();

		PxRigidStatic* b = physics->createRigidStatic(PxTransform(PxVec3(40.0f, 0.0f, 0.0f)));
		b->attachShape(*sharedShape);
		scene->addActor(*b);
		b->setGlobalPose(PxTransform(PxVec3(41.0f, 0.0f, 0.0f)));
		check(hitAt(scene, 41.0f, 0.0f), "reused handle: new shape is at its pose");
		check(!hitAt(scene, 31.0f, 0.0f), "reused handle: removed shape is still gone");
		scene->removeActor(*b, false);
		b->release();
	}

	// 4. Bulk pattern: N static shapes, move every one, remove every other one, query all.
	{
		const int N = 2000;
		std::vector<PxRigidStatic*> actors;
		actors.reserve(N);
		for (int i = 0; i < N; ++i)
		{
			PxRigidStatic* a = physics->createRigidStatic(PxTransform(PxVec3(0.0f, float(i) * 2.0f, 0.0f)));
			a->attachShape(*sharedShape);
			scene->addActor(*a);
			a->setGlobalPose(PxTransform(PxVec3(100.0f, float(i) * 2.0f, 0.0f)));
			actors.push_back(a);
		}
		for (int i = 0; i < N; i += 2)
		{
			scene->removeActor(*actors[i], false);
			actors[i]->release();
		}
		bool allOk = true;
		for (int i = 0; i < N; ++i)
		{
			const bool expectHit = (i & 1) != 0;
			if (hitAt(scene, 100.0f, float(i) * 2.0f) != expectHit)
				allOk = false;
		}
		check(allOk, "bulk move + remove: live shapes moved, removed shapes gone");
		for (int i = 1; i < N; i += 2)
		{
			scene->removeActor(*actors[i], false);
			actors[i]->release();
		}
	}

	// 5. Dynamic shapes across several move/flush/remove cycles.
	{
		std::vector<PxRigidDynamic*> actors;
		for (int i = 0; i < 200; ++i)
		{
			PxRigidDynamic* a = physics->createRigidDynamic(PxTransform(PxVec3(float(i), 200.0f, 0.0f)));
			a->attachShape(*sharedShape);
			scene->addActor(*a);
			actors.push_back(a);
		}
		bool allOk = true;
		for (int round = 0; round < 4; ++round)
		{
			printf("dynamic round %d: move\n", round);
			for (int i = 0; i < 200; ++i)
				if (actors[i])
					actors[i]->setGlobalPose(PxTransform(PxVec3(float(i) + 10.0f * round, 200.0f, 0.0f)));
			printf("dynamic round %d: remove\n", round);
			for (int i = 1; i < 200; i += 3)
				if (actors[i])
					scene->removeActor(*actors[i], false);
			printf("dynamic round %d: query\n", round);
			for (int i = 0; i < 200; ++i)
			{
				if (i % 3 == 1) continue;
				if (!hitAt(scene, float(i) + 10.0f * round, 200.0f))
					allOk = false;
			}
			printf("dynamic round %d: release removed\n", round);
			for (int i = 0; i < 200; ++i)
				if (i % 3 == 1 && actors[i]) { actors[i]->release(); actors[i] = NULL; }
		}
		check(allOk, "dynamic multi-round move/flush/remove stays consistent");
		for (int i = 0; i < 200; ++i)
			if (actors[i]) { scene->removeActor(*actors[i], false); actors[i]->release(); }
	}

	printf(gFailures ? "RESULT: %d failure(s)\n" : "RESULT: all checks passed\n", gFailures);
	scene->release();
	sharedShape->release();
	physics->release();
	dispatcher->release();
	foundation->release();
	return gFailures ? 1 : 0;
}

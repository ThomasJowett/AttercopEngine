#pragma once

#include "Scene/Components/DistanceJoint2DComponent.h"
#include "Scene/Components/PrismaticJoint2DComponent.h"
#include "Scene/Components/RevoluteJoint2DComponent.h"
#include "Scene/Components/TargetJoint2DComponent.h"
#include "Scene/Components/WeldJoint2DComponent.h"
#include "Scene/Components/WheelJoint2DComponent.h"

// Every 2D joint component, for code that handles them all alike
#define JOINT_COMPONENTS WeldJoint2DComponent, DistanceJoint2DComponent, RevoluteJoint2DComponent, PrismaticJoint2DComponent, WheelJoint2DComponent, TargetJoint2DComponent

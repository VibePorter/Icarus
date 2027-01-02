target_sources(dxhr PRIVATE
	AnimComponentV2.cpp
	AnimConvert.cpp
	AnimDecoder.cpp
	AnimGraph.cpp
	AnimNodes/AnimCrouchNode.cpp
	AnimNodes/AnimMovementNode.cpp
	AnimNodes/AnimOccupationNode.cpp
	BodyFall.cpp
	Ragdoll.cpp
	RagdollSimulation.cpp
	AnimGraphGame.cpp
	AnimGraphRun.cpp
	AnimInterpNode.cpp
	AnimStateGraph.cpp
	AnimFragment.cpp
	AnimPipelineNode.cpp
	FaceFx.cpp
	AnimPose.cpp
	PoseMatrices.cpp
	AnimPoseNode.cpp
	AnimNodes/AnimAdditiveNode.cpp
	AnimNodes/AnimFaceFxNode.cpp
	AnimNodes/AnimFragmentNode.cpp
	AnimNodes/AnimGraphFragmentNode.cpp)

if (ENABLE_IMGUI)
	target_sources(dxhr PRIVATE
		Inspector.cpp)
endif()

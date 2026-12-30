target_sources(dxhr PRIVATE
	AnimComponentV2.cpp
	AnimConvert.cpp
	AnimDecoder.cpp
	AnimGraph.cpp
	AnimFragment.cpp
	AnimPipelineNode.cpp
	AnimPose.cpp
	AnimPoseNode.cpp
	AnimNodes/AnimAdditiveNode.cpp
	AnimNodes/AnimFragmentNode.cpp)

if (ENABLE_IMGUI)
	target_sources(dxhr PRIVATE
		Inspector.cpp)
endif()

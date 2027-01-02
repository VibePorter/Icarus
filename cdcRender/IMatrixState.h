#pragma once
#include <cstdint>

namespace cdc {

struct PoseData {
	uint32_t numMatrices;
	uint32_t padding[3];
	float data[];

	inline float *getMatrix(uint32_t index) {
		return &data[16 * index];
	}

	inline float *getVector(uint32_t index) {
		return &data[16 * numMatrices + 4 * index];
	}
};

class IMatrixState {
public:
	virtual void resize(uint32_t) = 0;
	// virtual void method_04() = 0;
	// virtual void method_08() = 0;
	// virtual void method_0C() = 0;
	// virtual void method_10() = 0;
	// virtual void method_14() = 0;
	// virtual void method_18() = 0;
	// virtual void method_1C() = 0;
	// virtual void method_20() = 0;
	// virtual void method_24() = 0;
	// virtual void method_28() = 0;
	// virtual void method_2C() = 0;
	// virtual void method_30() = 0;
	// virtual inline uint8_t method_34() { return 0; };
	virtual ~IMatrixState() = default; // 38

	// our own addition
	virtual PoseData *getPose() = 0; // null until the first resize, and only for that frame
};

}

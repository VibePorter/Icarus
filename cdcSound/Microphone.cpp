#include <cmath>
#include "Microphone.h"
#include "SoundRooms.h"
#include "cdcMath/Math.h"
#include "cdcMath/MatrixInlines.h"
#include "cdcMath/VectorInlines.h"

namespace cdc {

Microphone g_microphone;

void Microphone::GetRelativePositionVector(
	SoundTypes::Controls3d *controls3d,
	Vector4 *pVector,
	float *pDistance)
{
	Vector3 position {
		controls3d->position[0],
		controls3d->position[1],
		controls3d->position[2]};

	Vector relativePosition = m_viewMatrix * position;

	float distance = sqrtf(Dot3(relativePosition, relativePosition));
	relativePosition.SafeNormalize3();

	*pVector = {relativePosition};
	*pDistance = distance;
}

bool Microphone::Hear(SoundTypes::Controls3d *controls3d, float radius, bool useRooms, Vector4 *pVector, float *pDistance) { // 0x5E6CF0
	if (!useRooms) {
		GetRelativePositionVector(controls3d, pVector, pDistance);
		return true;
	}
	const float *at = controls3d->position;
	const Vector3 from {m_position};
	const auto heard = gSoundRooms.Hear(from, {at[0], at[1], at[2]}, radius);
	if (!heard.isHeard)
		return false;
	SoundTypes::Controls3d seeming = *controls3d; // where it seems to be
	seeming.position[0] = from.x + heard.direction.x * heard.distance;
	seeming.position[1] = from.y + heard.direction.y * heard.distance;
	seeming.position[2] = from.z + heard.direction.z * heard.distance;
	GetRelativePositionVector(&seeming, pVector, pDistance);
	*pDistance = heard.distance;
	return true;
}

}

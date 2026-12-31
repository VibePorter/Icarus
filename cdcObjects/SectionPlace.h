#pragma once
#include "cdc/dtp/objecttypes/uberobject.h"
#include "cdcMath/Math.h"
#include "cdcWorld/cdcWorldTypes.h"

// Where the sections of an uber object are. Those that are attached have a point that lies on a point
// of another section, for example the buttons on the wall of a cabin. Matrices do not scale here.

cdc::Matrix SECTION_Place(cdc::Vector3Arg position, const cdc::Euler& rotation);
cdc::Matrix SECTION_Inverse(const cdc::Matrix& place);
cdc::Euler SECTION_Angles(const cdc::Matrix& place); // for Matrix::Build_XYZOrder

// Whether it is linked at all. Retail ignores other kinds of points
bool SECTION_IsAttached(const dtp::UberObjectProp::SectionProp& section, uint32_t index, uint32_t numSections);

// The point of a model. `pose` has a matrix for each segment, null is the model as it was built.
// The origin if there is no such point.
cdc::Matrix SECTION_Point(dtp::Model *model, uint32_t kind, int32_t point, const cdc::Matrix *pose);

// The segment that has the point
int32_t SECTION_PointSegment(dtp::Model *model, uint32_t kind, int32_t point);

// Moves a place along one of its own axes
void SECTION_Shift(cdc::Matrix& place, uint32_t axis, float distance);

// A section that can move takes the points of the whole object along, segment by segment. The scripts
// of lifts have their sensors there. 0x70FD1E
void SECTION_Carry(const cdc::Matrix *section, uint32_t numSection, cdc::Matrix *object, uint32_t numObject);

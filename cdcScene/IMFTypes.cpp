#include "IMFTypes.h"
#include "cdcResource/DTPTypes.h"

namespace cdc {

dtp::IntermediateMesh *GetIMFPointerFromId(uint32_t id) {
	return cdc::getDtp<dtp::IntermediateMesh>(id);
}

}

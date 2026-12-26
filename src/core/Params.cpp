#include "Params.h"

namespace gs
{
int findParam (std::string_view id)
{
    for (int i = 0; i < kNumParams; ++i)
        if (kParams[size_t (i)].id == id)
            return i;
    return -1;
}
} // namespace gs

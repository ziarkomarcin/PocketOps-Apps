#pragma once
#include <stdint.h>
#include <stddef.h>

namespace sysinfo {
struct Region { uint32_t start, size; };
struct FlashSpace {
    bool valid;
    uint32_t unallocated;
    uint32_t largestGap;
};

// Exclude the reserved prefix before the first partition. Count gaps only,
// never slack inside a partition. This is not a prediction of installer fit.
inline FlashSpace measure(Region* list, size_t count, uint32_t capacity) {
    if (!count) return {false,0,0};
    for (size_t i=1; i<count; ++i) {
        Region current = list[i];
        size_t j=i;
        while (j && list[j-1].start > current.start) {
            list[j]=list[j-1];
            --j;
        }
        list[j]=current;
    }
    FlashSpace result{true,0,0};
    uint32_t end = list[0].start;
    for (size_t i=0; i<count; ++i) {
        const auto& r=list[i];
        if (!r.size || r.start < end || r.start > capacity || r.size > capacity-r.start)
            return {false,0,0};
        const uint32_t gap=r.start-end;
        result.unallocated+=gap;
        if (gap > result.largestGap) result.largestGap=gap;
        end=r.start+r.size;
    }
    result.unallocated+=capacity-end;
    if (capacity-end > result.largestGap) result.largestGap=capacity-end;
    return result;
}
}

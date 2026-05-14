#include <stddef.h>

long alloc_count = 0;
long alloc_bytes = 0;
long free_count  = 0;
int  track_allocs = 0;
long alloc_by_bucket[8];

/* Workload counters */
long wl_xml_nodes_visited = 0;
long wl_templates_matched = 0;
long wl_output_chars_written = 0;

int size_to_bucket(size_t sz)
{
    if (sz <= 16)   return 0;
    if (sz <= 32)   return 1;
    if (sz <= 64)   return 2;
    if (sz <= 128)  return 3;
    if (sz <= 256)  return 4;
    if (sz <= 512)  return 5;
    if (sz <= 1024) return 6;
    return 7;
}
